// Domain: local-files
// @implements SPEC-ODEUM-LOCAL-FILES
#include "replace_file.hpp"
#include <system_error>

namespace odeum {
void replace_file(const std::filesystem::path& path, std::string_view contents) {
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    auto temporary = path;
    temporary += ".tmp";
    try {
        files_detail::write_through(temporary, contents);
        files_detail::rename_over(temporary, path);
    } catch (const std::filesystem::filesystem_error&) {
        std::error_code ignored; // the write's own failure is the one to report
        std::filesystem::remove(temporary, ignored);
        throw;
    }
}
}
