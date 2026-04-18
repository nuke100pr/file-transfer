#include "protocol.h"
#include "filename.h"
#include <algorithm>
#include <cstring>

bool validCode(const std::string& code) {
    return code.size() == 8 && code.find_first_not_of("0123456789") == std::string::npos;
}

static void pack(uint8_t* bytes, uint64_t n) {
    for (int i = 7; i >= 0; --i) {
        bytes[i] = uint8_t(n);
        n >>= 8;
    }
}

static uint64_t unpack(const uint8_t* bytes) {
    uint64_t value = 0;
    for (int i = 0; i < 8; ++i) value = (value << 8) | bytes[i];
    return value;
}

void sendHeader(const Socket& peer, const Header& header, const std::string& code) {
    if (!validCode(code) || !safeName(header.name) || header.size > maxSize)
        throw Status::badHeader;
    uint8_t bytes[53 + maxName]{};
    std::memcpy(bytes, "LNF1", 4);
    std::memcpy(bytes + 4, code.data(), 8);
    bytes[12] = uint8_t(header.name.size());
    pack(bytes + 13, header.size);
    std::memcpy(bytes + 21, header.digest.data(), 32);
    std::memcpy(bytes + 53, header.name.data(), header.name.size());
    peer.sendAll(bytes, 53 + int(header.name.size()));
}

Header readHeader(const Socket& peer, const std::string& code) {
    uint8_t bytes[53];
    peer.receiveAll(bytes, sizeof bytes);
    Header header;
    header.size = unpack(bytes + 13);
    header.name.resize(bytes[12]); // The one-byte length limits this to 255 bytes.
    peer.receiveAll(header.name.data(), bytes[12]);
    if (std::memcmp(bytes, "LNF1", 4) || header.size > maxSize) throw Status::badHeader;
    if (std::memcmp(bytes + 4, code.data(), 8)) throw Status::wrongCode;
    if (!safeName(header.name)) throw Status::unsafeName;
    std::copy(bytes + 21, bytes + 53, header.digest.begin());
    return header;
}

void reply(const Socket& peer, Status status, uint64_t offset) {
    uint8_t bytes[9] = {static_cast<uint8_t>(status)};
    pack(bytes + 1, offset);
    peer.sendAll(bytes, status == Status::ready ? 9 : 1);
}

Status readReply(const Socket& peer) {
    Status status;
    do {
        peer.receiveAll(&status, 1);
    } while (status == Status::hashing);
    switch (status) {
    case Status::hello:
    case Status::ready:
    case Status::saved:
    case Status::already: return status;
    default: throw std::runtime_error(reason(status));
    }
}

uint64_t readOffset(const Socket& peer) {
    uint8_t bytes[8];
    peer.receiveAll(bytes, sizeof bytes);
    return unpack(bytes);
}

const char* reason(Status status) {
    switch (status) {
    case Status::busy: return "Receiver busy. Wait for a free transfer slot.";
    case Status::wrongCode: return "Wrong session code. Copy the current receiver code.";
    case Status::unsafeName: return "Unsafe filename. Rename the source and retry.";
    case Status::conflict: return "File conflict. Rename the source and retry.";
    case Status::inUse: return "Destination in use. Wait for the other transfer.";
    case Status::disk: return "Storage error. Free disk space and check folder permissions and links.";
    case Status::mismatch: return "Checksum failed. Keep the source unchanged and send again from scratch.";
    default: return "Invalid protocol. Check that both sides run LanFile v1.";
    }
}
