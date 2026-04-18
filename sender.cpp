#include "transfer.h"
#include "storage.h"
#include "progress.h"
#include "filename.h"
#include <algorithm>
#include <atomic>
#include <csignal>
#include <thread>
#include <iostream>

using Clock = std::chrono::steady_clock;

static std::atomic<bool> paused{false};
static_assert(std::atomic<bool>::is_always_lock_free);

static void pauseTransfer(int) {
    paused.store(true);
}

static void checkPause() {
    if (paused.load())
        throw std::runtime_error("Paused. Run the same send command again to resume.");
}

static void waitUntil(Clock::time_point deadline) {
    while (Clock::now() < deadline) {
        checkPause();
        std::this_thread::sleep_until(std::min(deadline, Clock::now() + std::chrono::milliseconds(50)));
    }
    checkPause();
}

static void require(Status actual, Status expected) {
    if (actual != expected) throw std::runtime_error(reason(Status::badHeader));
}

struct Source {
    fs::path path;
    fs::file_time_type modified;
    Header header;
    File input;

    void checkUnchanged() const {
        if (fs::file_size(path) != header.size || fs::last_write_time(path) != modified)
            throw std::runtime_error("Source changed. Wait for writes to finish and retry.");
    }
};

static void upload(const std::string& ip, const std::string& code, const Source& source,
                   uint32_t limit) {
    const auto& header = source.header;
    FILE* input = source.input.get();
    auto peer = connectTo(ip);
    require(readReply(peer), Status::hello);
    checkPause();
    sendHeader(peer, header, code);
    auto status = readReply(peer);
    checkPause();
    if (status == Status::already) {
        std::cout << "Already received: " << header.name << std::endl;
        return;
    }
    require(status, Status::ready);
    uint64_t offset = readOffset(peer);
    if (offset > header.size) throw std::runtime_error(reason(Status::badHeader));
    seekTo(input, offset);
    std::cout << "Sending from byte " << offset << std::endl;
    Progress progress(header.name + ": Sending", offset, header.size);
    if (offset == header.size) progress.update(offset);
    char buffer[chunkSize];
    uint64_t sent = 0;
    auto start = Clock::now();
    // Use smaller writes at low rates to stay well inside the receiver's idle timeout.
    uint64_t rate = uint64_t(limit) * 1024;
    uint64_t block = rate ? std::min<uint64_t>(chunkSize, rate / 4) : chunkSize;
    while (sent < header.size - offset) {
        checkPause();
        int count = int(std::min<uint64_t>(block, header.size - offset - sent));
        if (std::fread(buffer, 1, count, input) != size_t(count))
            throw std::runtime_error("Source changed or read failed. Check the file and retry.");
        if (rate) {
            // Absolute deadlines avoid accumulating scheduler delay on every chunk.
            std::chrono::duration<double> due(double(sent + count) / rate);
            waitUntil(start + std::chrono::duration_cast<Clock::duration>(due));
        }
        // Catch edits to the already-sent prefix before the receiver can publish.
        if (offset + sent + count == header.size) source.checkUnchanged();
        peer.sendAll(buffer, count);
        sent += count;
        progress.update(offset + sent);
    }
    std::cout << "Sent " << sent << " bytes this connection\nWaiting for receiver verification" << std::endl;
    require(readReply(peer), Status::saved);
    std::cout << "Verified and saved on receiver as " << header.name << std::endl;
}

void sendFile(const std::string& ip, const std::string& code, const fs::path& path, uint32_t limit) {
    if (!fs::is_regular_file(path))
        throw std::runtime_error("Missing or invalid file. Check the path to a regular file.");
    auto name = path.filename().u8string();
    if (!safeName(name)) throw std::runtime_error(reason(Status::unsafeName));
    auto size = fs::file_size(path);
    if (size > maxSize) throw std::runtime_error("File too large. Choose a smaller file.");
    auto modified = fs::last_write_time(path);
    std::signal(SIGINT, pauseTransfer);
    std::cout << "Preparing " << name << std::endl;
    auto input = openSource(path);
    Header header{name, size, hashFile(input.get(), checkPause)};
    Source source{path, modified, header, std::move(input)};
    for (int attempt = 0; ; ++attempt) {
        checkPause();
        source.checkUnchanged();
        try {
            // Each connection negotiates its own offset. Sent bytes may still be in TCP buffers.
            upload(ip, code, source, limit);
            return;
        } catch (const NetworkError& error) {
            checkPause();
            std::cerr << error.what() << std::endl;
            if (attempt == 3)
                throw std::runtime_error("Run the same command to resume. Use the new code if receive restarted.");
            int delay = 1 << attempt;
            std::cerr << "Retrying in " << delay << " s" << std::endl;
            waitUntil(Clock::now() + std::chrono::seconds(delay));
        }
    }
}
