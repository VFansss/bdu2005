// H.264 through Android's MediaCodec.
#include "movie_colours.hpp"
#include "movie_layout.hpp"
#include "system_movie_decoder.hpp"

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>

#include <algorithm>
#include <cstring>
#include <deque>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace bomb2k5 {
namespace {

constexpr std::int32_t kWidth = 480;
constexpr std::int32_t kHeight = 272;
constexpr std::int32_t kPlanar = 19;      // COLOR_FormatYUV420Planar
constexpr std::int32_t kSemiPlanar = 21;  // COLOR_FormatYUV420SemiPlanar
constexpr std::int32_t kPackedSemiPlanar = 39;            // COLOR_FormatYUV420PackedSemiPlanar
constexpr std::int32_t kQualcommSemiPlanar = 0x7FA30C00;  // COLOR_QCOM_FormatYUV420SemiPlanar

std::string g_problem;  // not told yet

void report(const char* problem) {
    std::cerr << "[movie] " << problem << '\n';
    g_problem = problem;
}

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
        report("no H.264 decoder starts");
        return false;
    }

    void push(std::span<const std::uint8_t> data, std::uint64_t microseconds, bool) override {
        for (int attempt = 0; attempt < 60 && codec_ != nullptr && !failed_; ++attempt) {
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
        if (!failed_) report("the decoder takes no more pictures");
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
        const std::uint8_t* const colours = shown_.data() + kWidth * kHeight;
        const YuvPicture p{.light = shown_.data(), .u = colours, .v = colours + kWidth * kHeight / 4, .pitch = kWidth, .colour_pitch = kWidth / 2, .full_range = full_range_};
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
            const auto offset = static_cast<std::size_t>(info.offset);
            if (from != nullptr && info.size > 0 && offset < room) {
                read_layout(static_cast<std::size_t>(index));
                ready_.push_back(layout_.pack({from + offset, room - offset}, kWidth, kHeight));
            }
            AMediaCodec_releaseOutputBuffer(codec_, static_cast<std::size_t>(index), false);
        }
    }

    void read_format() {
        AMediaFormat* format = AMediaCodec_getOutputFormat(codec_);
        std::int32_t range = 1;
        AMediaFormat_getInt32(format, "color-range", &range);
        std::cerr << "[movie] " << AMediaFormat_toString(format) << '\n';
        full_range_ = range != 2;
        find_layout(format);
        AMediaFormat_delete(format);
    }

    // Each picture may say better than the whole movie where its colours are.
    void read_layout(std::size_t index) {
        AMediaFormat* format = AMediaCodec_getBufferFormat(codec_, index);
        if (format == nullptr) return;
        find_layout(format);
        AMediaFormat_delete(format);
    }

    void find_layout(AMediaFormat* format) {
        void* image = nullptr;
        std::size_t size = 0;
        if (AMediaFormat_getBuffer(format, "image-data", &image, &size) && image != nullptr)
            if (const auto layout = MovieLayout::read({static_cast<const std::uint8_t*>(image), size}, kWidth, kHeight)) {
                layout_ = *layout;
                return;
            }
        // Without a description, guess from the name of the format. Phones have many names, "flexible" among them: a movie
        // with wrong colours is better than none.
        std::int32_t kind = kPlanar;
        std::int32_t pitch = kWidth;
        std::int32_t rows = kHeight;
        AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_COLOR_FORMAT, &kind);
        AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_STRIDE, &pitch);
        AMediaFormat_getInt32(format, "slice-height", &rows);
        const bool mixed = kind == kSemiPlanar || kind == kPackedSemiPlanar || kind == kQualcommSemiPlanar;
        layout_ = MovieLayout::of(static_cast<std::size_t>(std::max(pitch, kWidth)), static_cast<std::size_t>(std::max(rows, kHeight)), mixed);
    }

    AMediaCodec* codec_ = nullptr;
    std::deque<std::vector<std::uint8_t>> ready_;  // in the order they are shown
    std::vector<std::uint8_t> shown_;
    std::uint32_t first_ = 0;                      // number of the first of `ready_`
    MovieLayout layout_ = MovieLayout::of(kWidth, kHeight, false);
    bool full_range_ = true;
    bool failed_ = false;
};

}  // namespace

std::string take_movie_problem() { return std::exchange(g_problem, {}); }

std::shared_ptr<pspweb::MovieDecoder> make_system_movie_decoder() { return std::make_shared<AndroidMovieDecoder>(); }

}  // namespace bomb2k5
