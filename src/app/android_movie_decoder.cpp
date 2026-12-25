// H.264 through Android's MediaCodec.
#include "movie_colours.hpp"
#include "system_movie_decoder.hpp"

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>

#include <cstring>
#include <deque>
#include <iostream>
#include <utility>
#include <vector>

namespace bomb2k5 {
namespace {

constexpr std::int32_t kWidth = 480;
constexpr std::int32_t kHeight = 272;
constexpr std::int32_t kPlanar = 19;      // COLOR_FormatYUV420Planar
constexpr std::int32_t kSemiPlanar = 21;  // COLOR_FormatYUV420SemiPlanar

class AndroidMovieDecoder final : public pspweb::MovieDecoder {
public:
    ~AndroidMovieDecoder() override { close(); }

    bool open() override {
        close();
        failed_ = false;
        // Android's own decoder first: movies this small cost it little, and it answers sooner than most chips,
        // which want many pictures before they give back the first.
        for (const char* name : {"c2.android.avc.decoder", "OMX.google.h264.decoder", ""}) {
            codec_ = *name != '\0' ? AMediaCodec_createCodecByName(name) : AMediaCodec_createDecoderByType("video/avc");
            if (codec_ == nullptr) continue;
            AMediaFormat* format = AMediaFormat_new();
            AMediaFormat_setString(format, AMEDIAFORMAT_KEY_MIME, "video/avc");
            AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_WIDTH, kWidth);
            AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_HEIGHT, kHeight);
            AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_COLOR_FORMAT, 0x7F420888);  // YUV 4:2:0, whatever the order
            const bool ready = AMediaCodec_configure(codec_, format, nullptr, nullptr, 0) == AMEDIA_OK && AMediaCodec_start(codec_) == AMEDIA_OK;
            AMediaFormat_delete(format);
            if (ready) return true;
            AMediaCodec_delete(std::exchange(codec_, nullptr));
        }
        return false;
    }

    void push(std::span<const std::uint8_t> data, std::uint64_t microseconds, bool) override {
        for (int attempt = 0; attempt < 20 && codec_ != nullptr && !failed_; ++attempt) {
            const ssize_t index = AMediaCodec_dequeueInputBuffer(codec_, 5000);
            receive(0);
            if (index < 0) continue;
            std::size_t room = 0;
            std::uint8_t* to = AMediaCodec_getInputBuffer(codec_, static_cast<std::size_t>(index), &room);
            if (to == nullptr || room < data.size()) break;
            std::memcpy(to, data.data(), data.size());
            if (AMediaCodec_queueInputBuffer(codec_, static_cast<std::size_t>(index), 0, data.size(), microseconds, 0) != AMEDIA_OK) break;
            return;
        }
        failed_ = true;
    }

    bool take(std::uint32_t number, std::uint8_t* rgba, std::uint32_t stride) override {
        receive(ready_.empty() && first_ <= number ? 10000 : 0);
        while (!ready_.empty() && first_ <= number) {
            shown_ = std::move(ready_.front());
            ready_.pop_front();
            ++first_;
        }
        if (shown_.empty()) return false;
        const std::size_t lights = static_cast<std::size_t>(pitch_) * static_cast<std::size_t>(rows_);
        const std::uint8_t* const colours = shown_.data() + lights;
        YuvPicture p{.light = shown_.data(), .pitch = static_cast<std::size_t>(pitch_), .full_range = full_range_};
        p.u = colours;
        if (mixed_) {
            p.v = colours + 1;
            p.colour_pitch = p.pitch;
            p.step = 2;
        } else {
            p.v = colours + lights / 4;
            p.colour_pitch = p.pitch / 2;
        }
        to_rgba(p, kWidth, kHeight, rgba, stride);
        return true;
    }

    [[nodiscard]] bool failed() const override { return failed_; }

    void close() override {
        if (codec_ != nullptr) {
            AMediaCodec_stop(codec_);
            AMediaCodec_delete(std::exchange(codec_, nullptr));
        }
        ready_.clear();
        shown_.clear();
        first_ = 0;
    }

private:
    void receive(std::int64_t wait_us) {
        while (codec_ != nullptr && !failed_) {
            AMediaCodecBufferInfo info{};
            const ssize_t index = AMediaCodec_dequeueOutputBuffer(codec_, &info, wait_us);
            if (index == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
                read_format();
                continue;
            }
            if (index == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) continue;
            if (index < 0) return;
            wait_us = 0;
            std::size_t room = 0;
            const std::uint8_t* from = AMediaCodec_getOutputBuffer(codec_, static_cast<std::size_t>(index), &room);
            const std::size_t needed = static_cast<std::size_t>(pitch_) * static_cast<std::size_t>(rows_) * 3 / 2;
            const auto offset = static_cast<std::size_t>(info.offset);
            if (from != nullptr && info.size > 0) {
                std::vector<std::uint8_t> picture(needed);  // the last rows may be missing: they are not shown
                if (offset < room) std::memcpy(picture.data(), from + offset, std::min(needed, room - offset));
                ready_.push_back(std::move(picture));
            }
            AMediaCodec_releaseOutputBuffer(codec_, static_cast<std::size_t>(index), false);
        }
    }

    void read_format() {
        AMediaFormat* format = AMediaCodec_getOutputFormat(codec_);
        std::int32_t kind = kPlanar;
        std::int32_t range = 1;
        pitch_ = kWidth;
        rows_ = kHeight;
        AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_COLOR_FORMAT, &kind);
        AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_STRIDE, &pitch_);
        AMediaFormat_getInt32(format, "slice-height", &rows_);
        AMediaFormat_getInt32(format, "color-range", &range);
        std::cerr << "[movie] " << AMediaFormat_toString(format) << '\n';
        AMediaFormat_delete(format);
        full_range_ = range != 2;
        mixed_ = kind == kSemiPlanar;
        if ((kind != kPlanar && kind != kSemiPlanar) || pitch_ < kWidth || rows_ < kHeight) failed_ = true;
    }

    AMediaCodec* codec_ = nullptr;
    std::deque<std::vector<std::uint8_t>> ready_;  // in the order they are shown
    std::vector<std::uint8_t> shown_;
    std::uint32_t first_ = 0;                      // number of the first of `ready_`
    std::int32_t pitch_ = kWidth;
    std::int32_t rows_ = kHeight;
    bool mixed_ = false;
    bool full_range_ = true;
    bool failed_ = false;
};

}  // namespace

std::shared_ptr<pspweb::MovieDecoder> make_system_movie_decoder() { return std::make_shared<AndroidMovieDecoder>(); }

}  // namespace bomb2k5
