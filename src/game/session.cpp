// Start sequence adapted from hell2k's src/host/main.cpp, without its Work Time Fun hooks.
#include "session.hpp"

#include "cheats.hpp"
#include "smart_bomb.hpp"

#include "jit_engine.hpp"
#include "region_jit.hpp"

#include "psprecomp/common.hpp"
#include "psprecomp/elf32.hpp"
#include "psprecomp/interpreter.hpp"

#include <algorithm>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace bdu2005 {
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

Session::Session(const Config& config) : runtime_(std::make_unique<psprecomp::Runtime>()) {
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
    translating_ = config.jit && regionjit::available();
    pspvjit::reset_jit();
    pspvjit::set_jit_enabled(config.jit && !translating_);
    psprecomp::set_runtime_missing_code_handler(translating_ ? &regionjit::run : &pspvjit::execute_jit_or_interpret);

    std::filesystem::create_directories(config.memstick);
    kernel_ = std::make_unique<pspweb::Kernel>(rt);
    kernel_->reserve(start, end - start, "module:" + module->name);
    if (config.cheats) {
        if (!install_cheats(rt.memory())) throw std::runtime_error("the cheats do not know this executable");
        kernel_->reserve(kCheatMemory, kCheatMemorySize, "cheats");
    }
    kernel_->set_roots(config.disc, config.memstick);
    if (!config.manifest.empty() && !kernel_->enable_webfs(config.manifest.string(), "disc"))
        throw std::runtime_error("the list of the disc's files is missing");
    kernel_->add_main_module(*module, start, end - start);
    kernel_->install(imports);
    install_smart_bomb(rt);
    // After every host function is registered: translated code has to stop at them.
    if (translating_) regionjit::start(rt, {.code_start = start, .code_end = end, .background = config.jit_in_background});
    kernel_->boot(elf.runtime_entry(base), module->gp, kGuestPath);
}

bool Session::frame(double budget_ms) {
    const bool alive = kernel_->frame(budget_ms);
    if (translating_) regionjit::compile_pending();
    return alive;
}

Session::~Session() = default;

}  // namespace bdu2005
