#include "transfer.h"
#include "storage.h"
#include "progress.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <random>
#include <mutex>
#include <vector>

static std::string sessionCode() {
    std::random_device random;
    std::uniform_int_distribution<int> digit(0, 9);
    std::string result;
    for (int i = 0; i < 8; ++i) result += char('0' + digit(random));
    return result;
}

static void instructions(const std::string& code) {
    auto addresses = localAddresses();
    std::cout << "Listening on TCP port " << port << "\nSession code " << code
              << "\nSaving files in " << fs::absolute("received").u8string() << '\n';
    if (addresses.empty())
        std::cout << "No LAN address found. Connect to a private network and restart.\n";
    else
        std::cout << "Share the command for your private network with the sender\n";
    for (const auto& [label, ip] : addresses) {
        std::cout << label << " (" << ip << ")\n";
#ifdef _WIN32
        std::cout << ".\\lanfile.exe send ";
#else
        std::cout << "./lanfile send ";
#endif
        std::cout << ip << " " << code << " \"project.zip\"\n";
    }
    std::cout << "Ready for transfers. Press Ctrl+C to stop." << std::endl;
}

static bool matches(const Socket& peer, FILE* file, const Header& header) {
    if (length(file) != header.size) return false;
    // Hashing a large file can take much longer than the socket idle timeout.
    using Clock = std::chrono::steady_clock;
    auto last = Clock::now();
    auto digest = hashFile(file, [&] {
        if (Clock::now() - last >= std::chrono::seconds(3)) {
            reply(peer, Status::hashing);
            last = Clock::now();
        }
    });
    return digest == header.digest;
}

// Keep only the active names under lock. Unrelated transfers run independently.
class Destination {
    inline static std::mutex mutex;
    inline static std::vector<std::string> active;
    std::string name;
public:
    explicit Destination(const std::string& name) : name(name) {
        std::lock_guard<std::mutex> guard(mutex);
        for (const auto& other : active)
            if (sameDestination(name, other)) throw Status::inUse;
        active.push_back(name);
    }
    ~Destination() {
        std::lock_guard<std::mutex> guard(mutex);
        active.erase(std::find(active.begin(), active.end(), name));
    }
    Destination(const Destination&) = delete;
    Destination& operator=(const Destination&) = delete;
};

static void receiveFile(const Socket& peer, const Header& header, const Storage& storage) {
    const auto& name = header.name;
    Destination reservation(name);
    if (auto existing = storage.existing(name)) {
        if (!matches(peer, existing.get(), header)) throw Status::conflict;
        reply(peer, Status::already);
        logLine(name + ": Already received");
        return;
    }
    auto key = partialName(header);
    auto part = storage.appendPart(key);
    uint64_t saved = length(part.get());
    if (saved > header.size) {
        part.reset();
        storage.discard(key);
        throw Status::mismatch;
    }
    if (fs::space("received/.partial").available < header.size - saved) throw Status::disk;

    reply(peer, Status::ready, saved);
    logLine(name + ": Receiving from byte " + std::to_string(saved));
    Progress progress(name + ": Receiving", saved, header.size);
    if (saved == header.size) progress.update(saved);
    char buffer[chunkSize];
    while (saved < header.size) {
        int capacity = int(std::min<uint64_t>(chunkSize, header.size - saved));
        int n = peer.receiveSome(buffer, capacity);
        if (std::fwrite(buffer, 1, n, part.get()) != size_t(n)) throw Status::disk;
        saved += n;
        progress.update(saved);
    }
    if (std::fclose(part.release())) throw Status::disk;
    logLine(name + ": Verifying");
    if (!matches(peer, storage.readPart(key).get(), header)) {
        storage.discard(key);
        throw Status::mismatch;
    }
    storage.publish(key, name);
    reply(peer, Status::saved);
    logLine(name + ": Verified and saved");
}

static void handlePeer(const Socket& peer, const std::string& code, const Storage& storage) {
    std::string label = "Incoming transfer";
    try {
        reply(peer, Status::hello);
        auto header = readHeader(peer, code);
        label = header.name;
        receiveFile(peer, header, storage);
        return;
    } catch (const NetworkError& error) {
        logLine(label + ": " + error.what());
        return;
    } catch (Status status) {
        logLine(label + ": " + reason(status));
        reply(peer, status);
    } catch (const std::exception& error) {
        logLine(label + ": " + error.what());
        reply(peer, Status::disk);
    }
}

void receive() {
    auto listener = listenForFiles();
    Storage storage;
    auto code = sessionCode();
    instructions(code);
    while (true) {
        auto peer = acceptPeer(listener);
        try {
            handlePeer(peer, code, storage);
        } catch (const NetworkError& error) {
            logLine(error.what());
        }
    }
}
