#include "transfer.h"
#include "storage.h"
#include "progress.h"
#include "filename.h"
#include <algorithm>
#include <iostream>

static void require(Status actual, Status expected) {
    if (actual != expected) throw std::runtime_error(reason(Status::badHeader));
}

static void upload(const std::string& ip, const std::string& code, const Header& header, FILE* input) {
    auto peer = connectTo(ip);
    require(readReply(peer), Status::hello);
    sendHeader(peer, header, code);
    auto status = readReply(peer);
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
    while (sent < header.size - offset) {
        int count = int(std::min<uint64_t>(chunkSize, header.size - offset - sent));
        if (std::fread(buffer, 1, count, input) != size_t(count))
            throw std::runtime_error("Source changed or read failed. Check the file and retry.");
        peer.sendAll(buffer, count);
        sent += count;
        progress.update(offset + sent);
    }
    std::cout << "Sent " << sent << " bytes this connection\nWaiting for receiver verification" << std::endl;
    require(readReply(peer), Status::saved);
    std::cout << "Verified and saved on receiver as " << header.name << std::endl;
}

void sendFile(const std::string& ip, const std::string& code, const fs::path& path) {
    if (!fs::is_regular_file(path))
        throw std::runtime_error("Missing or invalid file. Check the path to a regular file.");
    auto name = path.filename().u8string();
    if (!safeName(name)) throw std::runtime_error(reason(Status::unsafeName));
    auto size = fs::file_size(path);
    if (size > maxSize) throw std::runtime_error("File too large. Choose a smaller file.");
    auto modified = fs::last_write_time(path);
    std::cout << "Preparing " << name << std::endl;
    auto input = openSource(path);
    Header header{name, size, hashFile(input.get())};
    if (fs::file_size(path) != size || fs::last_write_time(path) != modified)
        throw std::runtime_error("Source changed. Wait for writes to finish and retry.");
    upload(ip, code, header, input.get());
}
