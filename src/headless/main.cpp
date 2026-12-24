// Runs the game without a window: interpreter only, software rendering, frames dumped to PPM.
// Start sequence adapted from hell2k's src/host/main.cpp, without its Work Time Fun hooks.
#include "smart_bomb.hpp"
#include "version.hpp"

#include "jit_engine.hpp"
#include "kernel.hpp"

#include "psprecomp/common.hpp"
#include "psprecomp/elf32.hpp"
#include "psprecomp/interpreter.hpp"
#include "psprecomp/runtime.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

constexpr std::uint32_t kWidth = 480;
constexpr std::uint32_t kHeight = 272;
constexpr const char* kGuestPath = "disc0:/PSP_GAME/SYSDIR/BOOT.BIN";

using Clock = std::chrono::steady_clock;

struct Press {
    int frame;
    int length;
    std::uint32_t buttons;
};

struct Options {
    std::filesystem::path disc;
    std::filesystem::path memstick;
    std::filesystem::path dump;  // prefix of the PPM files; empty: no pictures
    int frames = 600;
    int dump_every = 60;
    int seconds = 60;  // wall-clock limit, so that a stuck game never blocks a script
    bool jit = false;
    std::vector<Press> presses;
};

std::unordered_map<std::uint32_t, std::pair<std::string, std::uint32_t>> g_imports;

void dispatch_import(psprecomp::Runtime& rt, psprecomp::AllegrexContext& ctx) {
    const auto it = g_imports.find(ctx.pc);
    if (it != g_imports.end())
        bdu2005::call_system(rt, it->second.first, it->second.second, ctx);
    else
        rt.stop("unknown import stub at " + psprecomp::hex32(ctx.pc));
}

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
        else if (flag == "--jit") o.jit = value != "0";
        else if (flag == "--press") {  // frame:buttons in hex:length
            const auto a = value.find(':');
            const auto b = value.rfind(':');
            if (a == std::string::npos || a == b) return false;
            o.presses.push_back({std::stoi(value.substr(0, a)), std::stoi(value.substr(b + 1)),
                                 static_cast<std::uint32_t>(std::stoul(value.substr(a + 1, b - a - 1), nullptr, 16))});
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
    psprecomp::Runtime rt;
    const auto module_path = o.disc / "PSP_GAME" / "SYSDIR" / "BOOT.BIN";
    const auto elf = psprecomp::Elf32Image::from_file(module_path.string());
    const std::uint32_t base = psprecomp::kDefaultPspUserLoadBase;
    const auto relocations = elf.load_and_relocate(rt.memory(), base);
    const auto module = elf.find_module_info(rt.memory(), base);
    if (!module) {
        std::cerr << "no module info in " << module_path << '\n';
        return 1;
    }
    const auto imports = elf.scan_imports(rt.memory(), *module);

    std::uint32_t start = ~0u;
    std::uint32_t end = 0;
    for (std::size_t i = 0; i < elf.segments().size(); ++i) {
        if (elf.segments()[i].type != 1) continue;
        const std::uint32_t at = elf.segment_runtime_address(i, base);
        start = std::min(start, at);
        end = std::max(end, at + elf.segments()[i].memory_size);
    }

    for (const auto& import : imports) {
        g_imports[import.stub_address] = {import.library, import.nid};
        rt.register_function(import.stub_address, &dispatch_import, import.library + ":" + psprecomp::hex32(import.nid));
    }
    pspvjit::set_jit_enabled(o.jit);
    psprecomp::set_runtime_missing_code_handler(&pspvjit::execute_jit_or_interpret);

    auto kernel = std::make_unique<pspweb::Kernel>(rt);
    kernel->reserve(start, end - start, "module:" + module->name);
    kernel->set_roots(o.disc, o.memstick);
    kernel->add_main_module(*module, start, end - start);
    kernel->install(imports);
    bdu2005::install_smart_bomb(rt);
    kernel->boot(elf.runtime_entry(base), module->gp, kGuestPath);
    std::cout << "[load] " << module->name << " at " << psprecomp::hex32(start) << '-' << psprecomp::hex32(end) << ", "
              << imports.size() << " imports, " << relocations.total << " relocations" << std::endl;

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
    const auto began = Clock::now();
    auto window = began;
    double worst = 0;
    double ge_before = 0;
    int frame = 0;
    bool alive = true;
    while (alive && frame < o.frames && ms_since(began) < o.seconds * 1000.0) {
        std::uint32_t buttons = 0;
        for (const auto& p : o.presses)
            if (frame >= p.frame && frame < p.frame + p.length) buttons |= p.buttons;
        kernel->set_pad(buttons);
        const auto frame_began = Clock::now();
        alive = kernel->frame(50.0);
        worst = std::max(worst, ms_since(frame_began));
        ++frame;
        if (frame % 60 == 0) {
            const auto& ge = kernel->ge().stats();
            std::cout << "[frame " << frame << "] ms/frame=" << ms_since(window) / 60 << " worst=" << worst
                      << " ge_ms/frame=" << (kernel->ge_worker().busy_ms() - ge_before) / 60 << " lists=" << ge.lists
                      << " tris=" << ge.triangles << " sprites=" << ge.sprites
                      << " fb=" << psprecomp::hex32(kernel->display().framebuffer)
                      << " flips=" << kernel->display().flips << std::endl;
            kernel->ge().reset_stats();
            ge_before = kernel->ge_worker().busy_ms();
            window = Clock::now();
            worst = 0;
        }
        if (!o.dump.empty() && (!alive || frame == o.frames || (o.dump_every > 0 && frame % o.dump_every == 0))) {
            kernel->read_framebuffer(rgba.data());
            write_ppm(o.dump.string() + "." + std::to_string(frame) + ".ppm", rgba);
        }
    }
    finished = true;
    std::cout << "[end] " << frame << " frames in " << ms_since(began) << " ms"
              << (alive ? "" : ", guest stopped: " + kernel->halt_reason()) << std::endl;
    const auto jit = pspvjit::jit_stats();
    std::cout << "[jit] " << (pspvjit::jit_enabled() ? jit.backend_name : "off") << " blocks=" << jit.compiled_blocks
              << " rejected=" << jit.rejected_blocks << " hits=" << jit.jit_hits << " fallbacks=" << jit.interp_fallbacks
              << " compile_ms=" << jit.compile_ms << std::endl;
    kernel->dump_threads();
    return alive ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    std::cout << "bdu2005 " << bdu2005::version() << " headless" << std::endl;
    Options options;
    try {
        if (!parse(argc, argv, options)) {
            std::cerr << "usage: --disc <folder> --ms <folder> [--frames n] [--seconds n] [--dump prefix]"
                         " [--dump-every n] [--press frame:hex:length] [--jit 0|1]\n";
            return 2;
        }
        return run(options);
    } catch (const std::exception& e) {
        std::cerr << "fatal: " << e.what() << '\n';
        return 1;
    }
}
