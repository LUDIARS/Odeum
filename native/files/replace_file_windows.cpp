// Domain: local-files
// @implements SPEC-ODEUM-LOCAL-FILES
#ifdef _WIN32
#include "replace_file.hpp"
#include <windows.h>
#include <algorithm>
#include <memory>
#include <system_error>
#include <type_traits>

namespace odeum::files_detail {
namespace {
[[noreturn]] void fail(const char* step, const std::filesystem::path& path) {
    throw std::filesystem::filesystem_error(step, path, std::error_code(static_cast<int>(GetLastError()), std::system_category()));
}

struct CloseFile { void operator()(HANDLE handle) const noexcept { CloseHandle(handle); } };
using File = std::unique_ptr<std::remove_pointer_t<HANDLE>, CloseFile>;
}

void write_through(const std::filesystem::path& file, std::string_view contents) {
    const HANDLE handle = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) fail("Cannot create the file", file);
    const File out(handle);
    while (!contents.empty()) {
        const auto part = static_cast<DWORD>(std::min<std::size_t>(contents.size(), 1u << 20));
        DWORD written = 0;
        if (!WriteFile(out.get(), contents.data(), part, &written, nullptr) || written == 0) fail("Cannot write the file", file);
        contents.remove_prefix(written);
    }
    if (!FlushFileBuffers(out.get())) fail("Cannot flush the file", file);
}

void rename_over(const std::filesystem::path& from, const std::filesystem::path& to) {
    if (!MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) fail("Cannot replace the file", to);
}
}
#endif
