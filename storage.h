#pragma once
#include "protocol.h"
#include <filesystem>
#include <memory>

namespace fs = std::filesystem;
using File = std::unique_ptr<FILE, int (*)(FILE*)>;
File openSource(const fs::path& path);
uint64_t length(FILE* file);
void seekTo(FILE* file, uint64_t offset);
std::string partialName(const Header& header);

class Storage {
#ifdef _WIN32
    using Folder = void*;
#else
    using Folder = int;
#endif
    Folder root, parts;
    static Folder openFolder(const char* name);
    static void closeFolder(Folder folder);
    File open(const std::string& name, bool partial, bool append) const;
public:
    Storage();
    ~Storage();
    Storage(const Storage&) = delete;
    Storage& operator=(const Storage&) = delete;
    File existing(const std::string& name) const;
    File appendPart(const std::string& key) const;
    File readPart(const std::string& key) const;
    void discard(const std::string& key) const;
    void publish(const std::string& key, const std::string& name) const;
};

bool sameDestination(const std::string& a, const std::string& b);
