#pragma once

#include "cheats.hpp"
#include "input_script.hpp"
#include "profiler.hpp"
#include "session.hpp"

#include "ge.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace bdu2005 {

/// Drives a running game with commands appended to a text file, one per line. Without the simulated
/// clock runs are not repeatable frame by frame, so a tester looks at a picture, decides, and sends the next command:
///   run FRAMES | press HEX FRAMES [FRAMES AFTER] | stick X Y FRAMES | hold HEX (0 lets go)
///   shot FILE | peek HEX WORDS | poke HEX HEX | poke8 HEX HEX | freeze HEX HEX (at every frame) | save-ram FILE | say TEXT | quit | profile start | profile stop
///   skip-module | draw 0 (go faster without pictures) | draw 1 (some frames before the next picture)
class Remote {
public:
    Remote(std::filesystem::path file, Session& session, std::function<void(const std::filesystem::path&)> take_picture)
        : file_(std::move(file)), memory_(session.runtime().memory()), ge_(session.kernel().ge()), profiler_(session.runtime()),
          take_picture_(std::move(take_picture)) {}

    /// The input for the next frame. Waits for commands when there is nothing left to do. False: time to leave.
    bool next(Pad& pad) {
        while (left_ == 0) {
            if (after_ > 0) {
                left_ = after_;
                after_ = 0;
                pad_ = {};
            } else if (!read_command()) {
                return false;
            }
        }
        --left_;
        for (const auto& [address, value] : frozen_) memory_.aot_store32(address, value);
        pad = pad_;
        pad.buttons |= held_;
        return true;
    }

    void save_ram(const std::filesystem::path& file) const {
        std::ofstream out(file, std::ios::binary);
        std::vector<char> bytes(memory_.size());
        for (std::uint32_t i = 0; i < memory_.size(); ++i)
            bytes[i] = static_cast<char>(memory_.aot_load8(psprecomp::GuestMemory::kPhysicalBase + i));
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }

private:
    bool read_command() {
        std::ifstream in(file_, std::ios::binary);
        in.seekg(position_);
        std::string line;
        if (!in || !std::getline(in, line) || in.eof()) {  // a line without its end is still being written
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            return true;
        }
        position_ = in.tellg();
        if (!line.empty() && line.back() == '\r') line.pop_back();
        try {
            return execute(line);
        } catch (const std::exception& e) {
            std::cout << "[remote] " << line << ": " << e.what() << std::endl;
            return true;
        }
    }

    bool execute(const std::string& line) {
        std::istringstream words(line);
        std::string name;
        words >> name;
        pad_ = {};
        if (name == "quit") return false;
        if (name == "run") {
            words >> left_;
        } else if (name == "press") {
            words >> std::hex >> pad_.buttons >> std::dec >> left_ >> after_;
        } else if (name == "stick") {
            int x = 128;
            int y = 128;
            words >> x >> y >> left_;
            pad_.x = static_cast<std::uint8_t>(x);
            pad_.y = static_cast<std::uint8_t>(y);
        } else if (name == "hold") {
            words >> std::hex >> held_;
        } else if (name == "shot") {
            std::string file;
            words >> file;
            take_picture_(file);
        } else if (name == "draw") {
            bool on = true;
            words >> on;
            ge_.set_drawing(on);
        } else if (name == "peek") {
            std::uint32_t address = 0;
            int count = 1;
            words >> std::hex >> address >> std::dec >> count;
            std::cout << "[peek " << std::hex << address << ']';
            for (int i = 0; i < count; ++i)
                std::cout << ' ' << std::setw(8) << std::setfill('0')
                          << memory_.aot_load32(address + static_cast<std::uint32_t>(i) * 4);
            std::cout << std::dec << std::endl;
        } else if (name == "poke" || name == "poke8" || name == "freeze") {
            std::uint32_t address = 0;
            std::uint32_t value = 0;
            words >> std::hex >> address >> value;
            if (name == "freeze") frozen_[address] = value;
            else if (name == "poke") memory_.aot_store32(address, value);
            else memory_.aot_store8(address, static_cast<std::uint8_t>(value));
        } else if (name == "save-ram") {
            std::string file;
            words >> file;
            save_ram(file);
        } else if (name == "skip-module") {
            skip_module(memory_);
        } else if (name == "profile") {
            std::string what;
            words >> what;
            if (what == "start") {
                profiler_.start();
            } else {
                profiler_.stop();
                profiler_.report(60);
            }
        } else if (name == "say") {
            std::cout << line << std::endl;
        } else if (!name.empty()) {
            std::cout << "[remote] unknown command: " << line << std::endl;
        }
        return true;
    }

    std::filesystem::path file_;
    psprecomp::GuestMemory& memory_;
    pspweb::Ge& ge_;
    Profiler profiler_;
    std::function<void(const std::filesystem::path&)> take_picture_;
    std::streampos position_ = 0;
    Pad pad_;
    std::uint32_t held_ = 0;
    std::map<std::uint32_t, std::uint32_t> frozen_;
    int left_ = 0;
    int after_ = 0;
};

}  // namespace bdu2005
