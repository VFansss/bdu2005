#include "system_movie_decoder.hpp"

#ifdef _WIN32

#include <windows.h>

#include <mfapi.h>
#include <mferror.h>
#include <mftransform.h>

#include <algorithm>
#include <cstring>
#include <deque>
#include <type_traits>
#include <vector>

namespace bdu2005 {
namespace {

constexpr UINT32 kWidth = 480;
constexpr UINT32 kHeight = 272;

// CLSID_CMSH264DecoderMFT: the library that has it is not in every compiler.
constexpr GUID kH264Decoder = {0x62CE7E72, 0x4C71, 0x4D20, {0xB1, 0x5D, 0x45, 0x28, 0x31, 0xA8, 0x7D, 0x9D}};

template <typename T>
class Com {
public:
    Com() = default;
    ~Com() { reset(); }
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
    void reset() {
        if (p_ != nullptr) p_->Release();
        p_ = nullptr;
    }
    T** out() {
        reset();
        return &p_;
    }
    T* get() const { return p_; }
    T* operator->() const { return p_; }

private:
    T* p_ = nullptr;
};

/// Media Foundation, loaded by hand: the "N" editions of Windows do not have it, and must start all the same.
struct MediaFoundation {
    decltype(&MFStartup) startup = nullptr;
    decltype(&MFCreateSample) create_sample = nullptr;
    decltype(&MFCreateMemoryBuffer) create_buffer = nullptr;
    decltype(&MFCreateMediaType) create_type = nullptr;

    bool load() {
        const HMODULE library = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (library == nullptr) return false;
        const auto find = [library](const char* name, auto& function) {
            function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(reinterpret_cast<void*>(GetProcAddress(library, name)));
            return function != nullptr;
        };
        return find("MFStartup", startup) && find("MFCreateSample", create_sample) && find("MFCreateMemoryBuffer", create_buffer) &&
               find("MFCreateMediaType", create_type) && SUCCEEDED(startup(MF_VERSION, MFSTARTUP_LITE));
    }
};

class SystemMovieDecoder final : public pspweb::MovieDecoder {
public:
    bool start() {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        return (SUCCEEDED(com) || com == RPC_E_CHANGED_MODE) && mf_.load();
    }

    bool open() override {
        close();
        failed_ = false;
        Com<IMFAttributes> attributes;
        Com<IMFMediaType> input;
        if (FAILED(CoCreateInstance(kH264Decoder, nullptr, CLSCTX_INPROC_SERVER, IID_IMFTransform, reinterpret_cast<void**>(decoder_.out())))) return false;
        if (SUCCEEDED(decoder_->GetAttributes(attributes.out()))) attributes->SetUINT32(MF_LOW_LATENCY, TRUE);
        if (FAILED(mf_.create_type(input.out()))) return false;
        input->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        input->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
        input->SetUINT64(MF_MT_FRAME_SIZE, (static_cast<UINT64>(kWidth) << 32) | kHeight);
        if (FAILED(decoder_->SetInputType(0, input.get(), 0)) || !choose_output()) {
            decoder_.reset();
            return false;
        }
        decoder_->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
        return true;
    }

    void push(std::span<const std::uint8_t> data, std::uint64_t microseconds, bool) override {
        if (failed_ || decoder_.get() == nullptr) return;
        Com<IMFSample> sample;
        if (!new_sample(static_cast<DWORD>(data.size()), sample, data)) {
            failed_ = true;
            return;
        }
        sample->SetSampleTime(static_cast<LONGLONG>(microseconds) * 10);
        HRESULT result = decoder_->ProcessInput(0, sample.get(), 0);
        if (result == MF_E_NOTACCEPTING) {
            receive();
            result = decoder_->ProcessInput(0, sample.get(), 0);
        }
        if (FAILED(result)) failed_ = true;
        else receive();
    }

    bool take(std::uint32_t number, std::uint8_t* rgba, std::uint32_t stride) override {
        while (!ready_.empty() && first_ <= number) {
            shown_ = std::move(ready_.front());
            ready_.pop_front();
            ++first_;
        }
        if (shown_.empty()) return false;
        to_rgba(rgba, stride);
        return true;
    }

    [[nodiscard]] bool failed() const override { return failed_; }

    void close() override {
        decoder_.reset();
        ready_.clear();
        shown_.clear();
        first_ = 0;
    }

private:
    bool new_sample(DWORD size, Com<IMFSample>& sample, std::span<const std::uint8_t> data) {
        Com<IMFMediaBuffer> buffer;
        if (FAILED(mf_.create_sample(sample.out())) || FAILED(mf_.create_buffer(size, buffer.out()))) return false;
        if (!data.empty()) {
            BYTE* to = nullptr;
            if (FAILED(buffer->Lock(&to, nullptr, nullptr))) return false;
            std::memcpy(to, data.data(), data.size());
            buffer->Unlock();
            buffer->SetCurrentLength(size);
        }
        return SUCCEEDED(sample->AddBuffer(buffer.get()));
    }

    bool choose_output() {
        for (DWORD i = 0;; ++i) {
            Com<IMFMediaType> type;
            if (FAILED(decoder_->GetOutputAvailableType(0, i, type.out()))) return false;
            GUID subtype{};
            type->GetGUID(MF_MT_SUBTYPE, &subtype);
            if (IsEqualGUID(subtype, MFVideoFormat_NV12) == 0) continue;
            UINT64 size = 0;
            type->GetUINT64(MF_MT_FRAME_SIZE, &size);
            width_ = static_cast<UINT32>(size >> 32);  // of the picture in memory, which may have more rows than the movie
            height_ = static_cast<UINT32>(size);
            UINT32 range = MFNominalRange_Unknown;
            type->GetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, &range);
            full_range_ = range != MFNominalRange_16_235;  // the PSP's own movies use 0 to 255
            return width_ >= kWidth && height_ >= kHeight && SUCCEEDED(decoder_->SetOutputType(0, type.get(), 0));
        }
    }

    void receive() {
        while (!failed_) {
            MFT_OUTPUT_STREAM_INFO info{};
            decoder_->GetOutputStreamInfo(0, &info);
            Com<IMFSample> sample;
            const DWORD needed = std::max<DWORD>(info.cbSize, width_ * height_ * 3 / 2);
            if (!new_sample(needed, sample, {})) {
                failed_ = true;
                return;
            }
            MFT_OUTPUT_DATA_BUFFER output{};
            output.pSample = sample.get();
            DWORD status = 0;
            const HRESULT result = decoder_->ProcessOutput(0, 1, &output, &status);
            if (output.pEvents != nullptr) output.pEvents->Release();
            if (result == MF_E_TRANSFORM_NEED_MORE_INPUT) return;
            if (result == MF_E_TRANSFORM_STREAM_CHANGE) {
                if (!choose_output()) failed_ = true;
                continue;
            }
            Com<IMFMediaBuffer> buffer;
            BYTE* from = nullptr;
            DWORD size = 0;
            if (FAILED(result) || FAILED(sample->ConvertToContiguousBuffer(buffer.out())) || FAILED(buffer->Lock(&from, nullptr, &size))) {
                failed_ = true;
                return;
            }
            if (size >= width_ * height_ * 3 / 2) ready_.emplace_back(from, from + width_ * height_ * 3 / 2);
            else failed_ = true;
            buffer->Unlock();
        }
    }

    /// NV12: a plane of brightness, then one of colours at half the size. BT.601.
    void to_rgba(std::uint8_t* rgba, std::uint32_t stride) const {
        const auto byte = [](int v) { return static_cast<std::uint8_t>(std::clamp(v >> 8, 0, 255)); };
        struct Scale { int black, light, red_v, green_u, green_v, blue_u; };  // 256 is 1
        const Scale s = full_range_ ? Scale{0, 256, 359, 88, 183, 454} : Scale{16, 298, 409, 100, 208, 516};
        for (UINT32 y = 0; y < kHeight; ++y) {
            const std::uint8_t* light = &shown_[y * width_];
            const std::uint8_t* colour = &shown_[(height_ + y / 2) * width_];
            std::uint8_t* out = rgba + static_cast<std::size_t>(y) * stride * 4;
            for (UINT32 x = 0; x < kWidth; ++x, out += 4) {
                const int l = s.light * (light[x] - s.black) + 128;
                const int u = colour[x & ~1u] - 128;
                const int v = colour[x | 1u] - 128;
                out[0] = byte(l + s.red_v * v);
                out[1] = byte(l - s.green_u * u - s.green_v * v);
                out[2] = byte(l + s.blue_u * u);
                out[3] = 255;
            }
        }
    }

    MediaFoundation mf_;
    Com<IMFTransform> decoder_;
    std::deque<std::vector<std::uint8_t>> ready_;  // NV12, in the order they are shown
    std::vector<std::uint8_t> shown_;
    std::uint32_t first_ = 0;                      // number of the first of `ready_`
    UINT32 width_ = kWidth;
    UINT32 height_ = kHeight;
    bool full_range_ = true;
    bool failed_ = false;
};

}  // namespace

std::shared_ptr<pspweb::MovieDecoder> make_system_movie_decoder() {
    auto decoder = std::make_shared<SystemMovieDecoder>();
    if (!decoder->start()) return nullptr;
    return decoder;
}

}  // namespace bdu2005

#else

namespace bdu2005 {

std::shared_ptr<pspweb::MovieDecoder> make_system_movie_decoder() { return nullptr; }

}  // namespace bdu2005

#endif
