// Domain: local-files
// @implements SPEC-ODEUM-LOCAL-FILES
#ifndef _WIN32
#include "replace_file.hpp"
#include <cerrno>
#include <fcntl.h>
#include <system_error>
#include <unistd.h>

namespace odeum::files_detail {
namespace {
[[noreturn]] void fail(const char* step, const std::filesystem::path& path) {
    throw std::filesystem::filesystem_error(step, path, std::error_code(errno, std::generic_category()));
}

class Descriptor {
public:
    explicit Descriptor(int fd) : fd_(fd) {}
    ~Descriptor() { if (fd_ >= 0) ::close(fd_); }
    Descriptor(const Descriptor&) = delete;
    Descriptor& operator=(const Descriptor&) = delete;
    int get() const { return fd_; }
private:
    int fd_;
};
}

void write_through(const std::filesystem::path& file, std::string_view contents) {
    const Descriptor out(::open(file.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666));
    if (out.get() < 0) fail("Cannot create the file", file);
    while (!contents.empty()) {
        const auto written = ::write(out.get(), contents.data(), contents.size());
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) fail("Cannot write the file", file);
        contents.remove_prefix(static_cast<std::size_t>(written));
    }
    if (::fsync(out.get()) != 0) fail("Cannot flush the file", file);
}

void rename_over(const std::filesystem::path& from, const std::filesystem::path& to) {
    std::filesystem::rename(from, to);
    // The rename itself reaches the disk with the directory. Some file systems refuse to flush one;
    // the new contents are in place either way, so that is not a failure.
    const Descriptor directory(::open(to.has_parent_path() ? to.parent_path().c_str() : ".", O_RDONLY | O_CLOEXEC));
    if (directory.get() >= 0) static_cast<void>(::fsync(directory.get()));
}
}
#endif
