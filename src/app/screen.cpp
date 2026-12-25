#include "screen.hpp"

#include "session.hpp"

#include "ge_gl.hpp"

#include <SDL3/SDL.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <atomic>
#include <fstream>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace bomb2k5 {
namespace {

constexpr int kWidth = 480;
constexpr int kHeight = 272;

SDL_Window* create_window(SDL_WindowFlags flags, bool hidden) {
    flags |= SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (hidden ? SDL_WINDOW_HIDDEN : 0);
    SDL_Window* window = SDL_CreateWindow("bomb2k5", kWidth * 2, kHeight * 2, flags);
    if (window == nullptr) throw std::runtime_error(std::string("no window: ") + SDL_GetError());
    SDL_SetWindowMinimumSize(window, kWidth, kHeight);
#ifdef _WIN32
    if (auto* hwnd = static_cast<HWND>(SDL_GetPointerProperty(
            SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr))) {
        HINSTANCE instance = GetModuleHandleW(nullptr);
        if (auto* big = static_cast<HICON>(LoadImageW(
                instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED)))
            SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(big));
        if (auto* small_icon = static_cast<HICON>(LoadImageW(
                instance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED)))
            SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(small_icon));
    }
#endif
    return window;
}

void write_ppm(const std::filesystem::path& file, int width, int height, const std::vector<std::uint8_t>& rgba) {
    std::vector<char> rgb;
    rgb.reserve(rgba.size() / 4 * 3);
    for (std::size_t i = 0; i < rgba.size(); ++i)
        if (i % 4 != 3) rgb.push_back(static_cast<char>(rgba[i]));
    std::ofstream out(file, std::ios::binary);
    out << "P6\n" << width << ' ' << height << "\n255\n";
    out.write(rgb.data(), static_cast<std::streamsize>(rgb.size()));
}

/// The window and context of one kind of OpenGL.
struct GlTarget {
    SDL_Window* window = nullptr;
    SDL_GLContext context = nullptr;

    GlTarget(bool es, bool hidden) {
        SDL_GL_ResetAttributes();
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, es ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, es ? 0 : 3);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        SDL_SetHint(SDL_HINT_OPENGL_ES_DRIVER, es ? "1" : "0");
        window = create_window(SDL_WINDOW_OPENGL, hidden);
        context = SDL_GL_CreateContext(window);
        if (context == nullptr) fail(SDL_GetError());
        // Windows may answer with an old OpenGL 1.1 instead of an error.
        if (SDL_GL_GetProcAddress("glGenVertexArrays") == nullptr) fail("the driver is too old");
    }
    ~GlTarget() { close(); }
    GlTarget(const GlTarget&) = delete;
    GlTarget& operator=(const GlTarget&) = delete;

    void close() {
        if (context != nullptr) SDL_GL_DestroyContext(context);
        if (window != nullptr) SDL_DestroyWindow(window);
        context = nullptr;
        window = nullptr;
    }
    [[noreturn]] void fail(const std::string& why) {
        close();
        throw std::runtime_error(why);
    }
};

/// Everything but the constructor and `present` runs on the graphics thread.
class GlScreen final : public Screen {
public:
    GlScreen(bool es, Session& session, const Options& options)
        : target_(es, options.hidden), window_(target_.window), context_(target_.context),
          worker_(session.kernel().ge_worker()), session_(session), fixed_scale_(options.scale) {
        update_size();
        std::string problem;
        const auto init = [this, &problem] {
            if (!SDL_GL_MakeCurrent(window_, context_)) {
                problem = std::string("OpenGL does not start on the graphics thread: ") + SDL_GetError();
                return;
            }
            SDL_GL_SetSwapInterval(0);  // the game has its own clock
#ifdef HELL2K_DESKTOP_GL
            if (!hell2k_load_desktop_gl(reinterpret_cast<void* (*)(const char*)>(SDL_GL_GetProcAddress))) {
                problem = "this graphics driver lacks OpenGL 3.3";
                return;
            }
#endif
            renderer_ = std::make_unique<pspweb::GeGl>(session_.runtime().memory());
            if (!renderer_->init()) {
                problem = "the graphics programs do not compile with this driver";
                return;
            }
            std::cerr << "[video] " << reinterpret_cast<const char*>(glGetString(GL_RENDERER)) << '\n';
            max_scale_ = renderer_->max_render_scale();
            apply_scale();
        };
        if (options.threads) {
            SDL_GL_MakeCurrent(window_, nullptr);
            worker_.start(init);
        } else {
            init();
        }
        if (!problem.empty()) throw std::runtime_error(problem);
        session.kernel().ge().set_gl(renderer_.get());
    }

    ~GlScreen() override {
        worker_.call([this] {
            session_.kernel().ge().set_gl(nullptr);
            renderer_.reset();
            SDL_GL_MakeCurrent(window_, nullptr);
        });
    }

    SDL_Window* window() override { return window_; }

    void present() override {
        update_size();
        worker_.post([this] { renderer_->next_frame(); });
        if (waiting_.load() > 1) {
            ++skipped_;
            return;
        }
        ++waiting_;
        const auto& d = session_.kernel().display();
        worker_.post([this, fb = d.framebuffer, stride = d.stride, format = d.format] {
            apply_scale();
            renderer_->present(fb, stride, format, 0, width_.load(), height_.load());
            SDL_GL_SwapWindow(window_);
            --waiting_;
        });
    }

    void set_overlay(const std::vector<std::uint8_t>* rgba) override {
        if (rgba == nullptr && !overlay_) return;
        overlay_ = rgba != nullptr;
        worker_.post([this, copy = rgba != nullptr ? *rgba : std::vector<std::uint8_t>()] {
            renderer_->set_top_banner(copy.empty() ? nullptr : copy.data(), kWidth, kHeight);
        });
    }
    void set_scale(int scale) override { fixed_scale_ = scale; }
    [[nodiscard]] int scale() const override { return scale_; }
    [[nodiscard]] int max_scale() const override { return max_scale_; }

    void capture(const std::filesystem::path& file) override {
        const auto& d = session_.kernel().display();
        worker_.call([&] {
            const int w = kWidth * renderer_->render_scale();
            const int h = kHeight * renderer_->render_scale();
            GLuint texture = 0;
            GLuint target = 0;
            glGenTextures(1, &texture);
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glGenFramebuffers(1, &target);
            glBindFramebuffer(GL_FRAMEBUFFER, target);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
            renderer_->present(d.framebuffer, d.stride, d.format, target, w, h);
            std::vector<std::uint8_t> rgba(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
            glBindFramebuffer(GL_FRAMEBUFFER, target);
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());  // ES refuses GL_RGB
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glDeleteFramebuffers(1, &target);
            glDeleteTextures(1, &texture);
            const std::size_t line = static_cast<std::size_t>(w) * 4;
            for (std::size_t top = 0, bottom = static_cast<std::size_t>(h) - 1; top < bottom; ++top, --bottom)
                std::swap_ranges(&rgba[top * line], &rgba[top * line] + line, &rgba[bottom * line]);
            write_ppm(file, w, h, rgba);
        });
    }

private:
    void update_size() {
        int w = 0;
        int h = 0;
        SDL_GetWindowSizeInPixels(window_, &w, &h);
        width_ = w;
        height_ = h;
    }

    void apply_scale() {
        const int needed = std::max((width_.load() + kWidth - 1) / kWidth, (height_.load() + kHeight - 1) / kHeight);
        const int fixed = fixed_scale_;
        const int scale = std::clamp(fixed > 0 ? fixed : needed, 1, max_scale_.load());
        if (scale != renderer_->render_scale()) renderer_->set_render_scale(scale);
        scale_ = scale;
    }

    GlTarget target_;
    SDL_Window* window_;
    SDL_GLContext context_;
    pspweb::GeWorker& worker_;
    Session& session_;
    std::unique_ptr<pspweb::GeGl> renderer_;
    std::atomic<int> width_{kWidth};
    std::atomic<int> height_{kHeight};
    std::atomic<int> waiting_{0};
    std::atomic<int> fixed_scale_;
    std::atomic<int> scale_{1};
    std::atomic<int> max_scale_{1};
    bool overlay_ = false;
};

/// The emulated graphics chip draws in memory; the window only shows the result.
class SoftwareScreen final : public Screen {
public:
    SoftwareScreen(Session& session, const Options& options)
        : worker_(session.kernel().ge_worker()), session_(session), window_(create_window(0, options.hidden)) {
        renderer_ = SDL_CreateRenderer(window_, nullptr);
        if (renderer_ == nullptr) renderer_ = SDL_CreateRenderer(window_, SDL_SOFTWARE_RENDERER);
        texture_ = renderer_ == nullptr ? nullptr
            : SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, kWidth, kHeight);
        if (texture_ == nullptr) {
            const std::string why = SDL_GetError();
            SDL_DestroyWindow(window_);
            throw std::runtime_error("no picture at all: " + why);
        }
        SDL_SetRenderLogicalPresentation(renderer_, kWidth, kHeight, SDL_LOGICAL_PRESENTATION_LETTERBOX);
        SDL_SetTextureScaleMode(texture_, SDL_SCALEMODE_LINEAR);
        overlay_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, kWidth, kHeight);
        SDL_SetTextureBlendMode(overlay_, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(overlay_, SDL_SCALEMODE_NEAREST);
        std::cerr << "[video] software, shown with " << SDL_GetRendererName(renderer_) << '\n';
        if (options.threads) worker_.start([] {});
    }

    ~SoftwareScreen() override {
        worker_.call([] {});  // nothing may still be writing to the picture
        SDL_DestroyWindow(window_);
    }

    SDL_Window* window() override { return window_; }

    void present() override {
        if (waiting_.load() > 1) {
            ++skipped_;
        } else {
            ++waiting_;
            worker_.post([this] {
                session_.kernel().read_framebuffer(drawing_.data());
                const std::lock_guard lock(mutex_);
                std::swap(drawing_, shown_);
                fresh_ = true;
                --waiting_;
            });
        }
        {
            const std::lock_guard lock(mutex_);
            if (fresh_) SDL_UpdateTexture(texture_, nullptr, shown_.data(), kWidth * 4);
            fresh_ = false;
        }
        SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
        SDL_RenderClear(renderer_);
        SDL_RenderTexture(renderer_, texture_, nullptr, nullptr);
        if (!over_.empty()) SDL_RenderTexture(renderer_, overlay_, nullptr, nullptr);
        SDL_RenderPresent(renderer_);
    }

    void set_overlay(const std::vector<std::uint8_t>* rgba) override {
        if (rgba == nullptr) over_.clear();
        else over_ = *rgba;
        if (!over_.empty()) SDL_UpdateTexture(overlay_, nullptr, over_.data(), kWidth * 4);
    }
    void set_scale(int) override {}
    [[nodiscard]] int scale() const override { return 1; }
    [[nodiscard]] int max_scale() const override { return 1; }

    void capture(const std::filesystem::path& file) override {
        std::vector<std::uint8_t> rgba(kWidth * kHeight * 4);
        worker_.call([&] { session_.kernel().read_framebuffer(rgba.data()); });
        for (std::size_t i = 0; i < over_.size(); ++i) {
            const int alpha = over_[i | 3];
            rgba[i] = static_cast<std::uint8_t>((over_[i] * alpha + rgba[i] * (255 - alpha)) / 255);
        }
        write_ppm(file, kWidth, kHeight, rgba);
    }

private:
    pspweb::GeWorker& worker_;
    Session& session_;
    SDL_Window* window_;
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* texture_ = nullptr;
    SDL_Texture* overlay_ = nullptr;
    std::vector<std::uint8_t> over_;  // what overlay_ shows; empty: nothing
    std::vector<std::uint8_t> drawing_ = std::vector<std::uint8_t>(kWidth * kHeight * 4);
    std::vector<std::uint8_t> shown_ = std::vector<std::uint8_t>(kWidth * kHeight * 4);
    std::mutex mutex_;
    bool fresh_ = false;
    std::atomic<int> waiting_{0};
};

}  // namespace

std::unique_ptr<Screen> Screen::create(Session& session, const Options& options) {
    if (!options.software) {
        for (const bool es : {false, true}) {
#ifdef __ANDROID__
            if (!es) continue;
#endif
            try {
                return std::make_unique<GlScreen>(es, session, options);
            } catch (const std::exception& e) {
                std::cerr << "[video] " << (es ? "OpenGL ES 3" : "OpenGL 3.3") << " not used: " << e.what() << std::endl;
            }
        }
    }
    return std::make_unique<SoftwareScreen>(session, options);
}

}  // namespace bomb2k5
