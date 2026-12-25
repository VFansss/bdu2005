// The C++ side of android/app/src/main/java/org/bomb2k5/app/GameActivity.java.
#include "android.hpp"

#include <android/log.h>
#include <jni.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <optional>
#include <streambuf>
#include <string>
#include <utility>

namespace bomb2k5::android {
namespace {

std::atomic<std::uint32_t> g_touch{128u << 16 | 128u << 24};  // buttons, then x and y of the stick
std::atomic<bool> g_exit{false};
std::atomic<bool> g_physical{false};
std::atomic<const char*> g_minigame{"Skipping"};
std::atomic<std::uint64_t> g_stick{0};  // four numbers of 16 bits, in eighths of a pixel from -1024; 0 for none
std::mutex g_speed_mutex;
std::string g_speed;

struct NameWindow {
    std::mutex mutex;
    bool open = false;
    std::optional<NameRequest> request;  // until Java takes it
    std::optional<std::optional<std::string>> answer;
};
NameWindow g_name;

class LogBuffer final : public std::streambuf {
protected:
    int overflow(int c) override {
        const std::lock_guard lock(mutex_);
        if (c == '\n' || line_.size() > 900) {
            __android_log_write(ANDROID_LOG_INFO, "bomb2k5", line_.c_str());
            line_.clear();
        }
        if (c != '\n' && c != traits_type::eof()) line_.push_back(static_cast<char>(c));
        return 0;
    }

private:
    std::mutex mutex_;
    std::string line_;
};

}  // namespace

void log_to_system() {
    static LogBuffer out;
    static LogBuffer error;
    std::cout.rdbuf(&out);
    std::cerr.rdbuf(&error);
}

Pad touch() {
    const std::uint32_t now = g_touch.load();
    Pad pad;
    pad.buttons = now & 0xFFFF;
    pad.x = static_cast<std::uint8_t>(now >> 16);
    pad.y = static_cast<std::uint8_t>(now >> 24);
    return pad;
}
bool exit_requested() { return g_exit; }
void physical_input() { g_physical = true; }
void set_minigame(std::string_view name) { g_minigame = name.empty() ? "" : name.data(); }

void set_finger_stick(const std::optional<FingerStick>& stick) {
    std::uint64_t packed = 0;
    if (stick) {
        int shift = 0;
        for (const float value : {stick->x, stick->y, stick->knob_x, stick->knob_y}) {
            packed |= static_cast<std::uint64_t>(std::clamp(std::lround(value * 8) + 8192, 1L, 0x7FFFL)) << shift;
            shift += 16;
        }
    }
    g_stick = packed;
}

void set_speed(const std::string& text) {
    const std::lock_guard lock(g_speed_mutex);
    g_speed = text;
}

std::optional<std::optional<std::string>> ask_name(const NameRequest& request) {
    const std::lock_guard lock(g_name.mutex);
    if (!g_name.open) {
        g_name.open = true;
        g_name.answer.reset();
        g_name.request = request;
    }
    if (!g_name.answer) return {};
    g_name.open = false;
    return std::exchange(g_name.answer, {});
}

}  // namespace bomb2k5::android

extern "C" {

JNIEXPORT void JNICALL Java_org_bomb2k5_app_GameActivity_nativeSetTouch(JNIEnv*, jclass, jint buttons, jint x, jint y) {
    bomb2k5::android::g_touch = (static_cast<std::uint32_t>(buttons) & 0xFFFF) | (static_cast<std::uint32_t>(x) & 0xFF) << 16 |
                               (static_cast<std::uint32_t>(y) & 0xFF) << 24;
}
JNIEXPORT void JNICALL Java_org_bomb2k5_app_GameActivity_nativeRequestExit(JNIEnv*, jclass) { bomb2k5::android::g_exit = true; }
JNIEXPORT jboolean JNICALL Java_org_bomb2k5_app_GameActivity_nativeTakePhysical(JNIEnv*, jclass) {
    return bomb2k5::android::g_physical.exchange(false) ? JNI_TRUE : JNI_FALSE;
}
JNIEXPORT jstring JNICALL Java_org_bomb2k5_app_GameActivity_nativeMinigame(JNIEnv* env, jclass) {
    return env->NewStringUTF(bomb2k5::android::g_minigame);
}
JNIEXPORT jlong JNICALL Java_org_bomb2k5_app_GameActivity_nativeFingerStick(JNIEnv*, jclass) { return static_cast<jlong>(bomb2k5::android::g_stick.load()); }
JNIEXPORT jstring JNICALL Java_org_bomb2k5_app_GameActivity_nativeSpeed(JNIEnv* env, jclass) {
    const std::lock_guard lock(bomb2k5::android::g_speed_mutex);
    return env->NewStringUTF(bomb2k5::android::g_speed.c_str());
}

/// "limit text", once for each name the game asks for, or null.
JNIEXPORT jstring JNICALL Java_org_bomb2k5_app_GameActivity_nativeTakeNameRequest(JNIEnv* env, jclass) {
    auto& name = bomb2k5::android::g_name;
    const std::lock_guard lock(name.mutex);
    if (!name.request) return nullptr;
    const std::string text = std::to_string(name.request->limit) + ' ' + name.request->text;
    name.request.reset();
    return env->NewStringUTF(text.c_str());
}
/// Null: the player gave up.
JNIEXPORT void JNICALL Java_org_bomb2k5_app_GameActivity_nativeAnswerName(JNIEnv* env, jclass, jstring text) {
    std::optional<std::string> answer;
    if (text != nullptr) {
        const char* letters = env->GetStringUTFChars(text, nullptr);
        if (letters == nullptr) return;
        answer = letters;
        env->ReleaseStringUTFChars(text, letters);
    }
    auto& name = bomb2k5::android::g_name;
    const std::lock_guard lock(name.mutex);
    name.answer = std::move(answer);
}

}  // extern "C"
