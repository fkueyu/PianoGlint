#pragma once

#include <cstdio>
#include <memory>
#include <string>
#include <sys/stat.h>

namespace fs {
class File {
public:
    File() = default;
    explicit File(std::FILE *file) {
        if (file) file_.reset(file, std::fclose);
    }
    explicit operator bool() const { return bool(file_); }
    bool isDirectory() const { return false; }
    void close() { file_.reset(); }
    bool seek(size_t pos) { return file_ && std::fseek(file_.get(), pos, SEEK_SET) == 0; }
    int read() { return file_ ? std::fgetc(file_.get()) : -1; }

private:
    std::shared_ptr<std::FILE> file_;
};
}  // namespace fs

struct HostLittleFS {
    std::string root;

    const char *mountpoint() const { return root.c_str(); }
    bool exists(const char *path) const {
        struct stat info{};
        return stat((root + path).c_str(), &info) == 0;
    }
    fs::File open(const char *path) const {
        return fs::File(std::fopen((root + path).c_str(), "rb"));
    }
    bool rename(const char *from, const char *to) const {
        return std::rename((root + from).c_str(), (root + to).c_str()) == 0;
    }
    size_t totalBytes() const { return 1024 * 1024; }
    size_t usedBytes() const { return 0; }
};

extern HostLittleFS LittleFS;
