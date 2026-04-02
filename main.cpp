#include "transfer.h"
#include "protocol.h"
#include <iostream>
#include <charconv>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

static uint32_t parseLimit(const std::string& text) {
    uint32_t value = 0;
    const char* end = text.data() + text.size();
    auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end || value == 0)
        throw std::runtime_error("Invalid --limit-kib. Use a positive whole number up to 4294967295.");
    return value;
}

static int run(const std::vector<std::string>& args) {
    Network network;
    if (args.size() == 2 && args[1] == "receive") {
        receive();
    } else if ((args.size() == 5 || (args.size() == 7 && args[5] == "--limit-kib")) &&
               args[1] == "send") {
        if (!validAddress(args[2]))
            throw std::runtime_error("Invalid IPv4 address. Copy the receiver's address.");
        if (!validCode(args[3]))
            throw std::runtime_error("Invalid session code. Enter all eight digits.");
        uint32_t limit = args.size() == 7 ? parseLimit(args[6]) : 0;
        sendFile(args[2], args[3], fs::u8path(args[4]), limit);
    } else {
        std::cerr << "Usage: lanfile receive\n"
                  << "       lanfile send IPv4 CODE FILE [--limit-kib N]\n";
        return args.size() == 2 && args[1] == "--help" ? 0 : 2;
    }
    return 0;
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
#else
int main(int argc, char** argv) {
#endif
    try {
        std::vector<std::string> args;
        for (int i = 0; i < argc; ++i) args.push_back(fs::path(argv[i]).u8string());
        return run(args);
    } catch (Status status) {
        std::cerr << reason(status) << '\n';
    } catch (const fs::filesystem_error& error) {
        std::cerr << "Check the file path, disk space and permissions. " << error.what() << '\n';
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
    }
    return 1;
}
