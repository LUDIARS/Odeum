// Domain: local-files
// @implements SPEC-ODEUM-LOCAL-FILES
#pragma once
// Replaces a small operator file (settings, a sealed key) so that a crash or a power cut leaves
// either the old contents or the new, never a cut or empty file.
#include <filesystem>
#include <string_view>

namespace odeum {
// Creates the parent directories, writes `<path>.tmp`, flushes it to the disk and renames it over
// `path`. Throws std::filesystem::filesystem_error, with `path` as it was and no .tmp left behind.
// Two callers must not replace the same path at the same time.
void replace_file(const std::filesystem::path& path, std::string_view contents);

namespace files_detail { // replace_file_posix.cpp / replace_file_windows.cpp
void write_through(const std::filesystem::path& file, std::string_view contents);
void rename_over(const std::filesystem::path& from, const std::filesystem::path& to);
}
}
