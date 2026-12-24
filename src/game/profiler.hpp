#pragma once

#include "psprecomp/runtime.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <map>
#include <thread>
#include <utility>
#include <vector>

namespace bdu2005 {

/// Looks at the game's program counter thousands of times a second from another thread, to tell which parts
/// of the game cost most. The unprotected read is deliberate: a wrong sample now and then changes nothing.
class Profiler {
public:
    explicit Profiler(psprecomp::Runtime& runtime) : pc_(&runtime.cpu().pc) {}
    ~Profiler() { stop(); }
    Profiler(const Profiler&) = delete;
    Profiler& operator=(const Profiler&) = delete;

    void start() {
        stop();
        counts_.clear();
        running_ = true;
        thread_ = std::thread([this] {
            while (running_.load(std::memory_order_relaxed)) {
                const std::uint32_t pc = *static_cast<const volatile std::uint32_t*>(pc_);
                ++counts_[pc];
                const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(50);
                while (std::chrono::steady_clock::now() < until) {}  // sleeping takes 1 to 15 ms on Windows
            }
        });
    }

    void stop() {
        running_ = false;
        if (thread_.joinable()) thread_.join();
    }

    /// Prints the blocks of code with the most samples.
    void report(std::size_t lines) const {
        std::vector<std::pair<std::uint32_t, int>> sorted(counts_.begin(), counts_.end());
        std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        double total = 0;
        for (const auto& [pc, count] : sorted) total += count;
        std::cout << "[profile] " << total << " samples, " << sorted.size() << " blocks\n";
        for (std::size_t i = 0; i < std::min(lines, sorted.size()); ++i)
            std::cout << "[profile] " << std::hex << std::setw(8) << std::setfill('0') << sorted[i].first << std::dec
                      << ' ' << sorted[i].second * 100.0 / total << "%\n";
        std::cout << std::flush;
    }

private:
    const std::uint32_t* pc_;
    std::atomic<bool> running_{false};
    std::thread thread_;
    std::map<std::uint32_t, int> counts_;
};

}  // namespace bdu2005
