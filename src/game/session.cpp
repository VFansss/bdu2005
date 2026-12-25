// Start sequence adapted from hell2k's src/host/main.cpp, without its Work Time Fun hooks.
#include "session.hpp"

#include "bomb_seed.hpp"
#include "cheats.hpp"
#include "options_menu.hpp"
#include "piece_choice.hpp"
#include "player_name.hpp"
#include "quick_loading.hpp"
#include "smart_bomb.hpp"

#include "jit_engine.hpp"
#include "region_jit.hpp"

#include "psprecomp/common.hpp"
#include "psprecomp/elf32.hpp"
#include "psprecomp/interpreter.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace bomb2k5 {
namespace {

constexpr const char* kGuestPath = "disc0:/PSP_GAME/SYSDIR/BOOT.BIN";

std::unordered_map<std::uint32_t, std::pair<std::string, std::uint32_t>> g_imports;  // stub -> library, NID

void dispatch_import(psprecomp::Runtime& rt, psprecomp::AllegrexContext& ctx) {
    const auto it = g_imports.find(ctx.pc);
    if (it != g_imports.end())
        call_system(rt, it->second.first, it->second.second, ctx);
    else
        rt.stop("unknown import stub at " + psprecomp::hex32(ctx.pc));
}

}  // namespace

Session::Session(const Config& config) : runtime_(std::make_unique<psprecomp::Runtime>()), config_(config) {
    auto& rt = *runtime_;
    const auto path = config.disc / "PSP_GAME" / "SYSDIR" / "BOOT.BIN";
    if (!std::filesystem::is_regular_file(path)) throw std::runtime_error("BOOT.BIN not found in " + config.disc.string());
    const auto elf = psprecomp::Elf32Image::from_file(path.string());
    const std::uint32_t base = psprecomp::kDefaultPspUserLoadBase;
    (void)elf.load_and_relocate(rt.memory(), base);
    const auto module = elf.find_module_info(rt.memory(), base);
    if (!module || module->name != "Bomb") throw std::runtime_error("this is not the executable of Smart Bomb");
    const auto imports = elf.scan_imports(rt.memory(), *module);

    std::uint32_t start = ~0u;
    std::uint32_t end = 0;
    for (std::size_t i = 0; i < elf.segments().size(); ++i) {
        if (elf.segments()[i].type != 1) continue;
        const std::uint32_t at = elf.segment_runtime_address(i, base);
        start = std::min(start, at);
        end = std::max(end, at + elf.segments()[i].memory_size);
    }

    g_imports.clear();
    for (const auto& import : imports) {
        g_imports[import.stub_address] = {import.library, import.nid};
        rt.register_function(import.stub_address, &dispatch_import, import.library + ":" + psprecomp::hex32(import.nid));
    }
    pspvjit::reset_jit();
    set_jit(config.jit);

    std::filesystem::create_directories(config.memstick);
    kernel_ = std::make_unique<pspweb::Kernel>(rt);
    if (config.simulated_clock) kernel_->use_simulated_clock();
    kernel_->reserve(start, end - start, "module:" + module->name);
    // Always prepared, because debug mode may start later and code must not change once it has run.
    cheats_ready_ = install_cheats(rt.memory());
    if (cheats_ready_) kernel_->reserve(kCheatMemory, kCheatMemorySize, "cheats");
    kernel_->reserve(kOptionsMemory, kOptionsMemorySize, "options");
    if (install_quick_loading(rt.memory())) kernel_->reserve(kLoadingMemory, kLoadingMemorySize, "loading");
    if (install_piece_choice(rt.memory())) kernel_->reserve(kChoiceMemory, kChoiceMemorySize, "choice");
    kernel_->set_roots(config.disc, config.memstick);
    if (config.debug) enable_debug();
    if (!config.manifest.empty() && !kernel_->enable_webfs(config.manifest.string(), "disc"))
        throw std::runtime_error("the list of the disc's files is missing");
    kernel_->add_main_module(*module, start, end - start);
    kernel_->install(imports);
    skipping_ = config.skip_intro;
    if (skipping_) kernel_->set_movie_decoder(nullptr);  // the browser has one of its own
    install_smart_bomb(rt);
    if (!install_bomb_seed(rt, config.simulated_clock ? config.seed.value_or(1) : config.seed)) std::cerr << "[seed] unknown code: bombs cannot be repeated\n";
    // After every host function is registered: translated code has to stop at them.
    if (regionjit::available()) regionjit::start(rt, {.code_start = start, .code_end = end, .background = config.jit_in_background});
    kernel_->boot(elf.runtime_entry(base), module->gp, kGuestPath);
}

void Session::enable_debug() {
    if (debug_) return;
    debug_ = true;
    if (config_.debug_memstick.empty()) return;
    std::filesystem::create_directories(config_.debug_memstick);
    kernel_->set_roots(config_.disc, config_.debug_memstick);
}

void Session::skip_module() {
    if (debug_ && cheats_ready_) bomb2k5::skip_module(runtime_->memory());
}

void Session::set_jit(bool on) {
    translating_ = on && regionjit::available();
    pspvjit::set_jit_enabled(on && !translating_);
    psprecomp::set_runtime_missing_code_handler(translating_ ? &regionjit::run : &pspvjit::execute_jit_or_interpret);
}

void Session::read_finger(Pad& pad) {
    if (!cheats_ready_) return;
    // While the player types a name, and until the finger that typed is lifted, there is no finger for the game.
    typing_ = name_request().has_value() || (typing_ && pad.finger);
    Pad seen = pad;
    if (typing_) seen.finger = false;
    try {
        touch_.apply(runtime_->memory(), seen);
    } catch (const psprecomp::Error& e) {  // a puzzle that is not as expected: this touch is lost, the game goes on
        std::cerr << "[touch] " << touch_.minigame() << ": " << e.what() << '\n';
        touch_ = {};
        choose_piece(runtime_->memory(), 0);
        seen = pad;
        seen.finger = false;
    }
    pad.buttons = seen.buttons;
    pad.x = seen.x;
    pad.y = seen.y;
}

void Session::set_pad(const Pad& pad) {
    std::uint32_t buttons = pad.buttons;
    if (starting_) {
        constexpr int kTooLong = 60 * 20;  // something is not as expected: the buttons must not stay hidden
        waited_ = movie_left_ > 0 ? 0 : waited_ + 1;
        const std::string_view place = touch_.minigame();
        constexpr int kSettled = 30;  // before the title a menu exists for a few vblanks, and is never seen
        settled_ = place.empty() || place == "Scene" ? 0 : settled_ + 1;
        starting_ = settled_ < kSettled && cheats_ready_ && waited_ < kTooLong;
        skipping_ = skipping_ || (buttons & pspweb::pad::kStart) != 0;
        constexpr int kPeriod = 16;
        if (starting_ && skipping_ && movie_left_ > 0 && ++presses_ % kPeriod < kPeriod / 2) buttons |= pspweb::pad::kStart;
    }
    kernel_->set_pad(buttons, pad.x, pad.y);
}

bool Session::frame(double budget_ms) {
    if (debug_ && cheats_ready_) open_everything(runtime_->memory());
    const bool alive = kernel_->frame(budget_ms);
    constexpr int kMoviePause = 30;
    movie_left_ = take_movie_picture() ? kMoviePause : std::max(0, movie_left_ - 1);
    if (translating_) regionjit::compile_pending();
    return alive;
}

Session::~Session() = default;

}  // namespace bomb2k5
