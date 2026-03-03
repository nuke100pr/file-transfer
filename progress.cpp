#include "progress.h"
#include <iomanip>
#include <iostream>
#include <mutex>
#include <sstream>

void logLine(const std::string& message) {
    // Serialize one whole line, never the file or socket operations.
    static std::mutex output;
    std::lock_guard<std::mutex> guard(output);
    std::cout << message << std::endl;
}

Progress::Progress(const std::string& label, uint64_t offset, uint64_t size)
    : label(label), offset(offset), size(size) {}

void Progress::update(uint64_t position) {
    auto now = Clock::now();
    if (position != size && now - last < std::chrono::seconds(1)) return;
    last = now;
    double seconds = std::chrono::duration<double>(now - start).count();
    // A resumed prefix contributes to percent complete, never to this session's speed.
    double speed = seconds > 0 ? (position - offset) / seconds / (1024 * 1024) : 0;
    int percent = size ? int(100.0 * position / size) : 100;
    std::ostringstream line;
    line << label << " " << percent << "% | " << position << " of " << size
         << " bytes | " << std::fixed << std::setprecision(2) << speed << " MiB/s";
    logLine(line.str());
}
