// Domain: local-files
// @implements SPEC-ODEUM-LOCAL-FILES
#include "check.hpp"
#include "test_process_id.hpp"
#include <replace_file.hpp>
#include <odeum/bounded_file.hpp>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {
constexpr std::size_t limit = 8u << 20;

std::string contents(const fs::path& path) {
    const auto text = odeum::read_file_within(path, limit);
    check(text.has_value(), "The file can be read back");
    return *text;
}

void replace(const fs::path& root) {
    // The parent directories are made, and a non-ASCII path survives on every platform.
    const auto path = root / fs::path(u8"設定") / fs::path(u8"配信 用.json");
    auto temporary = path;
    temporary += ".tmp";
    odeum::replace_file(path, "first\n");
    check(contents(path) == "first\n", "A new file");
    const std::string large(3u << 20, 'x');
    odeum::replace_file(path, large);
    check(contents(path) == large, "Longer contents replace the old");
    std::ofstream(temporary) << "left behind by a crash";
    odeum::replace_file(path, "short");
    check(contents(path) == "short", "Shorter contents leave nothing of the old or of a stale .tmp");
    odeum::replace_file(path, "");
    check(contents(path).empty(), "Empty contents");
    check(!fs::exists(temporary), "No .tmp stays");
}

void failure(const fs::path& root) {
    // A directory with something in it cannot be replaced by a file on any platform.
    const auto path = root / "occupied";
    fs::create_directories(path);
    odeum::replace_file(path / "kept", "kept");
    bool failed = false;
    try { odeum::replace_file(path, "new"); } catch (const fs::filesystem_error&) { failed = true; }
    check(failed, "A failed rename is reported");
    check(contents(path / "kept") == "kept", "What was there stays");
    check(!fs::exists(root / "occupied.tmp"), "The .tmp is removed after a failure");
}
}

int main() {
    const auto root = fs::temp_directory_path() / ("odeum-files-" + std::to_string(odeum_test::process_id()));
    const int result = run([&] { replace(root); failure(root); });
    std::error_code ignored;
    fs::remove_all(root, ignored);
    return result;
}
