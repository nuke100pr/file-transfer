#include "storage.h"
#include <fcntl.h>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

File openSource(const fs::path& path) {
#ifdef _WIN32
    FILE* input = _wfopen(path.c_str(), L"rb");
#else
    FILE* input = std::fopen(path.c_str(), "rb");
#endif
    if (!input) throw std::runtime_error("Cannot read source. Check path and permissions.");
    return File(input, std::fclose);
}

uint64_t length(FILE* file) {
#ifdef _WIN32
    auto size = _filelengthi64(_fileno(file));
    if (size < 0) throw Status::disk;
    return size;
#else
    struct stat info{};
    if (fstat(fileno(file), &info) != 0 || info.st_size < 0) throw Status::disk;
    return info.st_size;
#endif
}

void seekTo(FILE* file, uint64_t offset) {
#ifdef _WIN32
    int rc = _fseeki64(file, offset, SEEK_SET);
#else
    int rc = fseeko(file, offset, SEEK_SET);
#endif
    if (rc) throw std::runtime_error("Cannot seek. Check that the source is a regular file.");
}

std::string partialName(const Header& h) {
    // The fixed-length hex digest and decimal size are separated from the full name.
    return hexDigest(hashText(hexDigest(h.digest) + ":" + std::to_string(h.size) + ":" + h.name)) + ".part";
}

Storage::Storage() : root(openFolder("received")) {
    try {
        parts = openFolder("received/.partial");
    } catch (...) {
        closeFolder(root);
        throw;
    }
}

Storage::~Storage() {
    closeFolder(parts);
    closeFolder(root);
}

File Storage::existing(const std::string& name) const { return open(name, false, false); }
File Storage::appendPart(const std::string& key) const { return open(key, true, true); }
File Storage::readPart(const std::string& key) const { return open(key, true, false); }

#ifdef _WIN32
static fs::path filePath(const std::string& name, bool partial) {
    return fs::path(partial ? L"received\\.partial" : L"received") / fs::u8path(name);
}

Storage::Folder Storage::openFolder(const char* name) {
    fs::path path(name);
    if (!CreateDirectoryW(path.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
        throw Status::disk;
    // Pin the directory without FILE_SHARE_DELETE and refuse junctions.
    HANDLE handle = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle == INVALID_HANDLE_VALUE) throw Status::disk;
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(handle, &info) ||
        !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        CloseHandle(handle);
        throw Status::disk;
    }
    return handle;
}

void Storage::closeFolder(Folder folder) { CloseHandle(folder); }

File Storage::open(const std::string& name, bool partial, bool append) const {
    auto path = filePath(name, partial);
    HANDLE handle = CreateFileW(path.c_str(), append ? GENERIC_WRITE : GENERIC_READ,
        FILE_SHARE_READ, nullptr, append ? OPEN_ALWAYS : OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        if (!partial && GetLastError() == ERROR_FILE_NOT_FOUND) return File(nullptr, std::fclose);
        throw partial ? Status::disk : Status::conflict;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(handle, &info) || GetFileType(handle) != FILE_TYPE_DISK ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) ||
        info.nNumberOfLinks != 1) {
        CloseHandle(handle);
        throw Status::disk;
    }
    int fd = _open_osfhandle(reinterpret_cast<intptr_t>(handle),
        _O_BINARY | (append ? _O_WRONLY | _O_APPEND : _O_RDONLY));
    if (fd == -1) { CloseHandle(handle); throw Status::disk; }
    FILE* file = _fdopen(fd, append ? "ab" : "rb");
    if (!file) { _close(fd); throw Status::disk; }
    return File(file, std::fclose);
}

void Storage::discard(const std::string& key) const {
    if (!DeleteFileW(filePath(key, true).c_str())) throw Status::disk;
}

void Storage::publish(const std::string& key, const std::string& name) const {
    if (!MoveFileW(filePath(key, true).c_str(), filePath(name, false).c_str())) {
        DWORD error = GetLastError();
        if (error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS) throw Status::conflict;
        throw Status::disk;
    }
}
#else
Storage::Folder Storage::openFolder(const char* name) {
    if (mkdir(name, 0700) != 0 && errno != EEXIST) throw Status::disk;
    int fd = ::open(name, O_DIRECTORY | O_NOFOLLOW | O_RDONLY);
    if (fd < 0) throw Status::disk;
    return fd;
}

void Storage::closeFolder(Folder folder) { close(folder); }

File Storage::open(const std::string& name, bool partial, bool append) const {
    int flags = O_NOFOLLOW | O_NONBLOCK | (append ? O_WRONLY | O_CREAT | O_APPEND : O_RDONLY);
    int fd = openat(partial ? parts : root, name.c_str(), flags, 0600);
    if (fd < 0) {
        if (!partial && errno == ENOENT) return File(nullptr, std::fclose);
        throw partial ? Status::disk : Status::conflict;
    }
    struct stat info{};
    if (fstat(fd, &info) || !S_ISREG(info.st_mode) || info.st_nlink != 1) {
        close(fd);
        throw Status::disk;
    }
    FILE* file = fdopen(fd, append ? "ab" : "rb");
    if (!file) { close(fd); throw Status::disk; }
    return File(file, std::fclose);
}

void Storage::discard(const std::string& key) const {
    if (unlinkat(parts, key.c_str(), 0)) throw Status::disk;
}

void Storage::publish(const std::string& key, const std::string& name) const {
    // An existence check alone would race a file created during the upload.
    if (renameat2(parts, key.c_str(), root, name.c_str(), RENAME_NOREPLACE)) {
        if (errno == EEXIST) throw Status::conflict;
        throw Status::disk;
    }
}
#endif

bool sameDestination(const std::string& a, const std::string& b) {
#ifdef _WIN32
    return CompareStringOrdinal(fs::u8path(a).c_str(), -1, fs::u8path(b).c_str(), -1, TRUE) == CSTR_EQUAL;
#else
    return a == b;
#endif
}
