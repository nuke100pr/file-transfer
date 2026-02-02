#pragma once
#include "network.h"
#include "checksum.h"

struct Header {
    std::string name;
    uint64_t size;
    Digest digest;
};

enum class Status : uint8_t {
    hello = 1, ready = 2, saved = 3, already = 4, hashing = 5,
    busy = 10, badHeader = 11, wrongCode = 12, unsafeName = 13,
    conflict = 14, inUse = 15, disk = 16, mismatch = 17
};

constexpr uint64_t maxSize = (uint64_t{1} << 61) - 1;
bool validCode(const std::string& code);
void sendHeader(const Socket& peer, const Header& header, const std::string& code);
Header readHeader(const Socket& peer, const std::string& code);
void reply(const Socket& peer, Status status, uint64_t offset = 0);
Status readReply(const Socket& peer);
uint64_t readOffset(const Socket& peer);
const char* reason(Status status);
