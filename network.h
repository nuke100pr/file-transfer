#pragma once
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
using Handle = SOCKET;
constexpr Handle invalid = INVALID_SOCKET;
#else
using Handle = int;
constexpr Handle invalid = -1;
#endif

constexpr int port = 50505;
constexpr int chunkSize = 64 * 1024;
struct NetworkError : std::runtime_error { using runtime_error::runtime_error; };

struct Network {
    Network();
    ~Network();
};

class Socket {
    Handle fd;
public:
    explicit Socket(Handle handle) : fd(handle) {}
    Socket(Socket&& other) noexcept : fd(std::exchange(other.fd, invalid)) {}
    ~Socket();
    Handle get() const { return fd; }
    void sendAll(const void* data, int size) const;
    int receiveSome(void* data, int capacity) const;
    void receiveAll(void* data, int size) const;
};

bool validAddress(const std::string& ip);
Socket connectTo(const std::string& ip);
Socket listenForFiles();
Socket acceptPeer(const Socket& listener);
std::vector<std::pair<std::string, std::string>> localAddresses();
