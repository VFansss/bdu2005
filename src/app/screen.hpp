#pragma once

#include <filesystem>
#include <memory>
#include <string>

struct SDL_Window;

namespace bdu2005 {

class Session;

/// Shows the game in a window. Two kinds: OpenGL, sharp at any size, and a software one at the PSP's own
/// resolution, for computers without a usable driver (virtual machines, remote desktops).
class Screen {
public:
    struct Options {
        bool hidden = false;
        bool threads = true;  // draw on a thread of its own
        bool software = false;
        int scale = 0;        // internal resolution, in PSP screens; 0: as sharp as the window needs
    };

    /// Tries OpenGL 3.3, then OpenGL ES 3 (ANGLE's libEGL.dll beside the program), then software.
    static std::unique_ptr<Screen> create(Session& session, const Options& options);
    virtual ~Screen() = default;

    virtual SDL_Window* window() = 0;
    /// Shows the game's current picture, unless the previous one is still being drawn.
    virtual void present() = 0;
    /// Writes the current picture to a PPM file, for tests.
    virtual void capture(const std::filesystem::path& file) = 0;

    /// Pictures that were not shown because drawing was late.
    [[nodiscard]] int skipped() const { return skipped_; }

protected:
    int skipped_ = 0;
};

}  // namespace bdu2005
