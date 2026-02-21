#include "transfer.h"
#include "protocol.h"
#include <iostream>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

static int run(const std::vector<std::string>& args) {
    Network network;
    if (args.size() == 2 && args[1] == "receive") {
        receive();
    } else if (args.size() == 5 && args[1] == "send") {
        if (!validAddress(args[2]))
            throw std::runtime_error("Invalid IPv4 address. Copy the receiver's address.");
        if (!validCode(args[3]))
            throw std::runtime_error("Invalid session code. Enter all eight digits.");
        sendFile(args[2], args[3], fs::u8path(args[4]));
    } else {
        std::cerr << "Usage: lanfile receive\n"
                  << "       lanfile send IPv4 CODE FILE\n";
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
