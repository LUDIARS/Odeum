// Domain: remote-runner
#pragma once
#ifdef _WIN32
#include <filesystem>
#include <string_view>

namespace odeum::runner {
void write_private_file_windows(const std::filesystem::path& path, std::string_view contents);
}
#endif
