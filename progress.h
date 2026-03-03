#pragma once
#include <chrono>
#include <cstdint>
#include <string>

void logLine(const std::string& message);

class Progress {
    using Clock = std::chrono::steady_clock;
    Clock::time_point start = Clock::now(), last = start;
    std::string label;
    uint64_t offset, size;
public:
    Progress(const std::string& label, uint64_t offset, uint64_t size);
    void update(uint64_t position);
};
