// Runs the ARM64 code of region_jit on another processor, through the Unicorn CPU emulator. Tests only.
// Unicorn is GPL-2.0, so nothing of it is here: these are the few declarations needed, and the library is loaded
// only when BOMB2K5_UNICORN holds its path (it comes with "pip install unicorn").
#pragma once

#include "region_jit.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

class UnicornMachine final : public regionjit::Arm64Machine {
public:
    /// Null when BOMB2K5_UNICORN is not set.
    static std::unique_ptr<UnicornMachine> create() {
        const char* path = std::getenv("BOMB2K5_UNICORN");
        if (path == nullptr || *path == '\0') return nullptr;
        return std::unique_ptr<UnicornMachine>(new UnicornMachine(path));
    }

    void prepare(std::uint8_t* code, std::size_t size, const std::uint8_t* const places[2], const Helper helpers[2]) override {
        if (uc_ != nullptr) close_(uc_);
        pages_.clear();
        check(open_(2, 0, &uc_), "open");  // ARM64, little endian
        std::uint64_t access = 0;
        constexpr int kAccess = 261;  // CPACR_EL1: floating point allowed
        check(read_(uc_, kAccess, &access), "read CPACR");
        access |= 3u << 20;
        check(write_(uc_, kAccess, &access), "write CPACR");
        share(code, size);
        share(stack_.data(), stack_.size());
        for (std::size_t i = 0; i < 2; ++i) {
            hooks_[i] = {this, helpers[i]};
            const auto at = reinterpret_cast<std::uintptr_t>(places[i]);
            std::size_t handle = 0;
            check(hook_(uc_, &handle, 4, reinterpret_cast<void*>(&called), &hooks_[i], at, at), "hook");
        }
    }

    void share(void* memory, std::size_t size) override {
        const auto from = reinterpret_cast<std::uintptr_t>(memory) & ~std::uintptr_t{4095};
        const auto to = (reinterpret_cast<std::uintptr_t>(memory) + size + 4095) & ~std::uintptr_t{4095};
        for (std::uintptr_t page = from; page < to;) {  // two objects may share a page
            if (pages_.contains(page)) {
                page += 4096;
                continue;
            }
            std::uintptr_t end = page;
            while (end < to && !pages_.contains(end)) {
                pages_[end] = true;
                end += 4096;
            }
            check(map_(uc_, page, end - page, 7, reinterpret_cast<void*>(page)), "map");
            page = end;
        }
    }

    void changed(const std::uint8_t* code, std::size_t size) override {
        const auto at = reinterpret_cast<std::uintptr_t>(code);
        (void)control_(uc_, 0x48000009, at, at + size);  // UC_CTL_TB_REMOVE_CACHE; new code was never run: errors do not matter
    }

    std::uint32_t call(const std::uint8_t* function, const void* first, void* second) override {
        if (++calls_ % 50000 == 0) (void)control_(uc_, 0x4000000A);  // UC_CTL_TB_FLUSH: Unicorn 2.1.4 crashes when its memory for code is full
        const std::uint64_t end = reinterpret_cast<std::uintptr_t>(stack_.data());  // never code: the emulator stops there
        const std::uint64_t top = (end + stack_.size() - 64) & ~std::uint64_t{15};
        const std::uint64_t arguments[2] = {reinterpret_cast<std::uintptr_t>(first), reinterpret_cast<std::uintptr_t>(second)};
        check(write_(uc_, 199, &arguments[0]), "x0");
        check(write_(uc_, 200, &arguments[1]), "x1");
        check(write_(uc_, 2, &end), "x30");
        check(write_(uc_, 4, &top), "sp");
        check(start_(uc_, reinterpret_cast<std::uintptr_t>(function), end, 0, 0), "run");
        std::uint64_t after = 0;
        check(read_(uc_, 4, &after), "sp");
        if (after != top) throw std::runtime_error("the stack pointer was not restored");
        std::uint64_t result = 0;
        check(read_(uc_, 199, &result), "x0");
        return static_cast<std::uint32_t>(result);
    }

    ~UnicornMachine() override { if (uc_ != nullptr) close_(uc_); }

private:
    struct Hook { UnicornMachine* machine; Helper helper; };

    explicit UnicornMachine(const char* path) {
#ifdef _WIN32
        const auto library = LoadLibraryA(path);
        const auto find = [&](const char* name) { return library == nullptr ? nullptr : reinterpret_cast<void*>(GetProcAddress(library, name)); };
#else
        void* library = dlopen(path, RTLD_NOW);
        const auto find = [&](const char* name) { return library == nullptr ? nullptr : dlsym(library, name); };
#endif
        const auto get = [&](auto& function, const char* name) {
            function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(find(name));
            if (function == nullptr) throw std::runtime_error(std::string("cannot use Unicorn at ") + path);
        };
        get(open_, "uc_open");
        get(close_, "uc_close");
        get(read_, "uc_reg_read");
        get(write_, "uc_reg_write");
        get(map_, "uc_mem_map_ptr");
        get(hook_, "uc_hook_add");
        get(start_, "uc_emu_start");
        get(control_, "uc_ctl");
        get(message_, "uc_strerror");
    }

    void check(int error, const char* what) const {
        if (error != 0) throw std::runtime_error(std::string("Unicorn, ") + what + ": " + message_(error));
    }

    static void called(void* uc, std::uint64_t, std::uint32_t, void* user) {
        const auto& hook = *static_cast<Hook*>(user);
        std::array<std::uint64_t, 3> x{};
        for (int i = 0; i < 3; ++i) hook.machine->read_(uc, 199 + i, &x[static_cast<std::size_t>(i)]);
        x[0] = hook.helper(static_cast<std::uint32_t>(x[0]), static_cast<std::uint32_t>(x[1]), static_cast<std::uint32_t>(x[2]));
        hook.machine->write_(uc, 199, x.data());
        // What a C function may destroy, destroyed: x1-x17 and v16-v31 (as d registers, which are enough here).
        const std::uint64_t rubbish = 0xDEADBEEFDEADBEEF;
        for (int i = 1; i < 18; ++i) hook.machine->write_(uc, 199 + i, &rubbish);
        constexpr int kD0 = 40;
        for (int i = 16; i < 32; ++i) hook.machine->write_(uc, kD0 + i, &rubbish);
    }

    void* uc_ = nullptr;
    std::uint64_t calls_ = 0;
    std::map<std::uintptr_t, bool> pages_;
    std::vector<std::uint8_t> stack_ = std::vector<std::uint8_t>(256 * 1024);
    std::array<Hook, 2> hooks_{};

    int (*open_)(int, int, void**) = nullptr;
    int (*close_)(void*) = nullptr;
    int (*read_)(void*, int, void*) = nullptr;
    int (*write_)(void*, int, const void*) = nullptr;
    int (*map_)(void*, std::uint64_t, std::uint64_t, std::uint32_t, void*) = nullptr;
    int (*hook_)(void*, std::size_t*, int, void*, void*, std::uint64_t, std::uint64_t, ...) = nullptr;
    int (*start_)(void*, std::uint64_t, std::uint64_t, std::uint64_t, std::size_t) = nullptr;
    int (*control_)(void*, std::uint32_t, ...) = nullptr;
    const char* (*message_)(int) = nullptr;
};
