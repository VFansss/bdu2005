// Runs the game without a window: interpreter only, software rendering, frames dumped to PPM.
#include "frame_rate.hpp"
#include "input_script.hpp"
#include "remote.hpp"
#include "session.hpp"
#include "version.hpp"

#include "jit_engine.hpp"
#include "region_jit.hpp"

#ifndef __EMSCRIPTEN__
#include "unicorn_machine.hpp"
#endif

#include "psprecomp/common.hpp"
#include "psprecomp/runtime.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

constexpr std::uint32_t kWidth = 480;
constexpr std::uint32_t kHeight = 272;

using Clock = std::chrono::steady_clock;

struct Options {
    std::filesystem::path disc;
    std::filesystem::path memstick;
    std::filesystem::path dump;  // prefix of the PPM files; empty: no pictures
    int frames = 600;
    int dump_every = 60;
    int seconds = 60;  // wall-clock limit, so that a stuck game never blocks a script
    bool debug = false;
    double budget_ms = 50;  // of each vblank: a small one shows what a slow device does
    int fps = 30;
    bool simulated_clock = false;  // equal runs, see Session::Config
    std::optional<std::uint32_t> seed;  // the same for every bomb
    bool jit = regionjit::available();
    bool jit_in_background = false;  // as in the app: a few regions at a time
    bool count = false;  // instructions that the translator leaves to the interpreter
    bomb2k5::InputScript script;
    std::filesystem::path remote;  // file with commands, see remote.hpp
};

double ms_since(Clock::time_point from) {
    return std::chrono::duration<double, std::milli>(Clock::now() - from).count();
}

bool parse(int argc, char** argv, Options& o) {
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string flag = argv[i];
        const std::string value = argv[i + 1];
        if (flag == "--disc") o.disc = value;
        else if (flag == "--ms") o.memstick = value;
        else if (flag == "--dump") o.dump = value;
        else if (flag == "--frames") o.frames = std::stoi(value);
        else if (flag == "--dump-every") o.dump_every = std::stoi(value);
        else if (flag == "--seconds") o.seconds = std::stoi(value);
        else if (flag == "--debug") o.debug = value != "0";
        else if (flag == "--fps") o.fps = std::stoi(value);
        else if (flag == "--budget") o.budget_ms = std::stod(value);
        else if (flag == "--simulated-clock") o.simulated_clock = value != "0";
        else if (flag == "--seed") o.seed = static_cast<std::uint32_t>(std::stoul(value));
        else if (flag == "--count-helpers") o.count = value != "0";
        else if (flag == "--jit") o.jit = value != "0";
        else if (flag == "--jit-background") o.jit_in_background = value != "0";
        else if (flag == "--remote") o.remote = value;
        else if (flag == "--press") {
            if (!o.script.add(value)) return false;
        } else {
            return false;
        }
    }
    return argc % 2 == 1 && !o.disc.empty() && !o.memstick.empty();
}

void write_ppm(const std::filesystem::path& path, const std::vector<std::uint8_t>& rgba) {
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << kWidth << ' ' << kHeight << "\n255\n";
    for (std::size_t i = 0; i < rgba.size(); i += 4) out.write(reinterpret_cast<const char*>(&rgba[i]), 3);
}

int run(const Options& o) {
    bomb2k5::Session session({.disc = o.disc, .memstick = o.memstick, .debug = o.debug, .jit = o.jit, .jit_in_background = o.jit_in_background, .seed = o.seed, .simulated_clock = o.simulated_clock});
    regionjit::count_helpers(o.count);
    auto& rt = session.runtime();
    auto& kernel = session.kernel();

    // A frame that never ends cannot be interrupted from inside: report where the guest is and leave.
    static std::atomic<bool> finished{false};
    std::thread([&rt, limit = o.seconds] {
        std::this_thread::sleep_for(std::chrono::seconds(limit + 5));
        if (finished.load()) return;
        std::cerr << "[watchdog] a frame did not end: pc=" << psprecomp::hex32(psprecomp::runtime_dispatch_pc())
                  << " ra=" << psprecomp::hex32(rt.cpu().gpr[31]) << std::endl;
        std::_Exit(3);
    }).detach();

    std::vector<std::uint8_t> rgba(kWidth * kHeight * 4);
    const auto take_picture = [&](const std::filesystem::path& file) {
        kernel.ge_worker().call([&] { kernel.read_framebuffer(rgba.data()); });
        write_ppm(file, rgba);
    };
    bomb2k5::Remote remote(o.remote, session, take_picture);
    // How loud the game is, 0 to 32768: the loudest sample since the last line of the report.
    // `cut`: how many samples were at the limit like the one before them, a wave with its top cut off, which crackles.
    static int loudest = 0;
    static int cut = 0;
    static int before[2] = {};
    kernel.set_audio_sink([](const std::int16_t* samples, std::uint32_t frames) {
        for (std::uint32_t i = 0; i < frames * 2; ++i) {
            const int level = std::abs(static_cast<int>(samples[i]));
            loudest = std::max(loudest, level);
            if (level >= 32767 && before[i % 2] >= 32767) ++cut;
            before[i % 2] = level;
        }
    });
    const auto began = Clock::now();
    auto window = began;
    double worst = 0;
    double ge_before = 0;
    std::uint64_t worst_interpreted = 0;  // blocks that the interpreter ran in one frame
    int frame = 0;
    bool alive = true;
    while (alive && frame < o.frames && ms_since(began) < o.seconds * 1000.0) {
        bomb2k5::Pad pad = o.script.at(frame);
        if (!o.remote.empty() && !remote.next(pad)) break;
        session.read_finger(pad);
        session.set_pad(pad);
        const auto frame_began = Clock::now();
        const std::uint64_t interpreted_before = regionjit::stats().interpreted;
        alive = session.frame(o.budget_ms);
        bomb2k5::set_game_rate(rt.memory(), o.fps);
        worst = std::max(worst, ms_since(frame_began));
        worst_interpreted = std::max(worst_interpreted, regionjit::stats().interpreted - interpreted_before);
        ++frame;
        if (frame % 60 == 0) {
            const auto& ge = kernel.ge().stats();
            std::cout << "[frame " << frame << "] ms/frame=" << ms_since(window) / 60 << " worst=" << worst << " interpreted=" << worst_interpreted
                      << " ge_ms/frame=" << (kernel.ge_worker().busy_ms() - ge_before) / 60 << " lists=" << ge.lists
                      << " tris=" << ge.triangles << " sprites=" << ge.sprites
                      << " fb=" << psprecomp::hex32(kernel.display().framebuffer)
                      << " flips=" << kernel.display().flips << " sound=" << std::exchange(loudest, 0) << " cut=" << std::exchange(cut, 0) << std::endl;
            kernel.ge().reset_stats();
            ge_before = kernel.ge_worker().busy_ms();
            window = Clock::now();
            worst = 0;
            worst_interpreted = 0;
        }
        if (!o.dump.empty() && (!alive || frame == o.frames || (o.dump_every > 0 && frame % o.dump_every == 0))) {
            take_picture(o.dump.string() + "." + std::to_string(frame) + ".ppm");
        }
    }
    finished = true;
    if (!alive && !o.remote.empty()) remote.save_ram(o.remote.string() + ".ram");  // to see what went wrong
    std::cout << "[end] " << frame << " frames in " << ms_since(began) << " ms"
              << (alive ? "" : ", guest stopped: " + kernel.halt_reason()) << std::endl;
    const auto jit = pspvjit::jit_stats();
    std::cout << "[jit] " << (pspvjit::jit_enabled() ? jit.backend_name : "off") << " blocks=" << jit.compiled_blocks
              << " rejected=" << jit.rejected_blocks << " hits=" << jit.jit_hits << " fallbacks=" << jit.interp_fallbacks
              << " compile_ms=" << jit.compile_ms << std::endl;
    const auto regions = regionjit::stats();
    std::cout << "[regions] " << regions.regions << " with " << regions.blocks << " blocks in " << regions.modules << " modules, "
              << regions.bytes / 1024 << " KB, " << regions.failed << " refused, " << regions.restarts << " restarts; calls=" << regions.calls
              << " interpreted=" << regions.interpreted << std::endl;
    std::vector<std::pair<std::uint64_t, int>> helpers;
    for (const auto& [kind, runs] : regions.helpers) helpers.emplace_back(runs, kind);
    std::sort(helpers.rbegin(), helpers.rend());
    for (std::size_t i = 0; i < std::min<std::size_t>(helpers.size(), 25); ++i)
        std::cout << "    kind " << helpers[i].second << ": " << helpers[i].first << '\n';
    kernel.dump_threads();
    return alive ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    std::cout << "bomb2k5 " << bomb2k5::version() << " headless" << std::endl;
#ifndef __EMSCRIPTEN__
    // With BOMB2K5_UNICORN another processor runs the ARM64 translation too, slowly.
    const auto machine = UnicornMachine::create();
    regionjit::set_arm64_machine(machine.get());
#endif
    Options options;
    try {
        if (!parse(argc, argv, options)) {
            std::cerr << "usage: --disc <folder> --ms <folder> [--frames n] [--seconds n] [--dump prefix]"
                         " [--dump-every n] [--press frame:hex:length] [--remote file] [--fps 30|60] [--budget ms] [--seed n] [--simulated-clock 0|1] [--debug 0|1] [--jit 0|1] [--jit-background 0|1] [--count-helpers 0|1]\n";
            return 2;
        }
        return run(options);
    } catch (const std::exception& e) {
        std::cerr << "fatal: " << e.what() << '\n';
        return 1;
    }
}
