#include "network.h"
#ifdef _WIN32
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/select.h>
#include <unistd.h>
#endif

Network::Network() {
#ifdef _WIN32
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data))
        throw NetworkError("Cannot start Winsock. Check Windows networking.");
#endif
}

Network::~Network() {
#ifdef _WIN32
    WSACleanup();
#endif
}

Socket::~Socket() {
    if (fd == invalid) return;
#ifdef _WIN32
    closesocket(fd);
#else
    close(fd);
#endif
}

void Socket::sendAll(const void* data, int size) const {
    auto bytes = static_cast<const char*>(data);
    while (size > 0) {
#ifdef _WIN32
        int n = send(fd, bytes, size, 0);
#else
        int n = send(fd, bytes, size, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
#endif
        if (n <= 0) throw NetworkError("Send timed out or disconnected. Check the network.");
        bytes += n;
        size -= n;
    }
}

int Socket::receiveSome(void* data, int capacity) const {
    int n;
    do {
        n = recv(fd, static_cast<char*>(data), capacity, 0);
#ifdef _WIN32
    } while (n < 0 && WSAGetLastError() == WSAEINTR);
#else
    } while (n < 0 && errno == EINTR);
#endif
    if (n < 0) throw NetworkError("Read timed out or failed. Check the peer and network.");
    if (!n) throw NetworkError("Connection closed. Check the other computer.");
    return n;
}

void Socket::receiveAll(void* data, int size) const {
    auto bytes = static_cast<char*>(data);
    while (size > 0) {
        int n = receiveSome(bytes, size);
        bytes += n;
        size -= n;
    }
}

static void option(Handle fd, int name, const void* value, int size) {
    if (setsockopt(fd, SOL_SOCKET, name, static_cast<const char*>(value), size))
        throw NetworkError("Cannot configure socket. Check OS network settings.");
}

static void setTimeouts(Handle fd) {
#ifdef _WIN32
    DWORD timeout = 15000;
#else
    timeval timeout{15, 0};
#endif
    option(fd, SO_RCVTIMEO, &timeout, sizeof timeout);
    option(fd, SO_SNDTIMEO, &timeout, sizeof timeout);
}

static Socket newSocket() {
    Socket result(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (result.get() == invalid) throw NetworkError("Cannot open TCP socket. Check networking.");
    return result;
}

static sockaddr_in endpoint() {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    return addr;
}

bool validAddress(const std::string& ip) {
    in_addr addr{};
    if (inet_pton(AF_INET, ip.c_str(), &addr) != 1) return false;
    auto first = ntohl(addr.s_addr) >> 24;
    return first > 0 && first < 224;
}

static void setBlocking(Handle fd, bool blocking) {
#ifdef _WIN32
    u_long mode = blocking ? 0 : 1;
    if (ioctlsocket(fd, FIONBIO, &mode))
#else
    if (fcntl(fd, F_SETFL, blocking ? 0 : O_NONBLOCK) == -1)
#endif
        throw NetworkError("Cannot change socket mode. Check system resources.");
}

Socket connectTo(const std::string& ip) {
    auto addr = endpoint();
    if (!validAddress(ip) || inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1)
        throw std::runtime_error("Invalid IPv4 address. Copy the receiver's address.");
    auto peer = newSocket();
    Handle fd = peer.get();
    // A blocking connect can otherwise take minutes when a firewall drops packets.
    setBlocking(fd, false);
    if (connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr)) {
#ifdef _WIN32
        bool pending = WSAGetLastError() == WSAEWOULDBLOCK;
        int length = sizeof(int);
        int nfds = 0;
#else
        bool pending = errno == EINPROGRESS && fd < FD_SETSIZE;
        socklen_t length = sizeof(int);
        int nfds = fd + 1;
#endif
        const char* failure = "Cannot connect. Check receive, IP and private firewall on TCP 50505.";
        if (!pending) throw NetworkError(failure);
        fd_set writeSet, errors;
        FD_ZERO(&writeSet);
        FD_SET(fd, &writeSet);
        errors = writeSet;
        timeval timeout{5, 0};
        int error = 0;
        if (select(nfds, nullptr, &writeSet, &errors, &timeout) <= 0 ||
            getsockopt(fd, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &length) ||
            error || !FD_ISSET(fd, &writeSet))
            throw NetworkError(failure);
    }
    setBlocking(fd, true);
    setTimeouts(fd);
    return peer;
}

Socket listenForFiles() {
    auto server = newSocket();
    int yes = 1;
#ifdef _WIN32
    option(server.get(), SO_EXCLUSIVEADDRUSE, &yes, sizeof yes);
#else
    option(server.get(), SO_REUSEADDR, &yes, sizeof yes);
#endif
    auto addr = endpoint();
    if (bind(server.get(), reinterpret_cast<sockaddr*>(&addr), sizeof addr) ||
        listen(server.get(), SOMAXCONN))
        throw NetworkError("TCP port 50505 unavailable. Stop the other listener and retry.");
    return server;
}

Socket acceptPeer(const Socket& listener) {
    Socket peer(accept(listener.get(), nullptr, nullptr));
    if (peer.get() == invalid) throw NetworkError("Accept failed. Restart the receiver.");
    setTimeouts(peer.get());
    return peer;
}

std::vector<std::pair<std::string, std::string>> localAddresses() {
    std::vector<std::pair<std::string, std::string>> result;
    auto add = [&](const std::string& label, sockaddr* address) {
        if (!address || address->sa_family != AF_INET) return;
        const auto& ip = reinterpret_cast<sockaddr_in*>(address)->sin_addr;
        char text[INET_ADDRSTRLEN]{};
        if (inet_ntop(AF_INET, &ip, text, sizeof text) &&
            validAddress(text) && (ntohl(ip.s_addr) >> 24) != 127)
            result.emplace_back(label, text);
    };
#ifdef _WIN32
    ULONG size = 15000;
    std::vector<unsigned char> storage(size);
    for (int attempt = 0; attempt < 3; ++attempt) {
        storage.resize(size);
        auto adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(storage.data());
        ULONG rc = GetAdaptersAddresses(AF_INET, 0, nullptr, adapters, &size);
        if (rc == ERROR_BUFFER_OVERFLOW) continue;
        if (rc != NO_ERROR) break;
        for (auto a = adapters; a; a = a->Next) {
            if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            char label[1024]{};
            if (!WideCharToMultiByte(CP_UTF8, 0, a->FriendlyName, -1, label,
                                     sizeof label, nullptr, nullptr)) continue;
            for (auto u = a->FirstUnicastAddress; u; u = u->Next)
                add(label, u->Address.lpSockaddr);
        }
        break;
    }
#else
    ifaddrs* adapters = nullptr;
    if (getifaddrs(&adapters) == 0) {
        for (auto a = adapters; a; a = a->ifa_next)
            if ((a->ifa_flags & IFF_UP) && !(a->ifa_flags & IFF_LOOPBACK))
                add(a->ifa_name, a->ifa_addr);
        freeifaddrs(adapters);
    }
#endif
    return result;
}
