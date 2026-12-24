// Domain: remote-runner
#include "private_file_windows.hpp"
#ifdef _WIN32
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>
#include <limits>
#include <memory>
#include <stdexcept>

namespace odeum::runner {
void write_private_file_windows(const std::filesystem::path& path, std::string_view contents) {
    if (contents.size() > std::numeric_limits<DWORD>::max()) throw std::runtime_error("Private file is too large");
    PSECURITY_DESCRIPTOR raw = nullptr;
    const auto converted = ConvertStringSecurityDescriptorToSecurityDescriptorW(
        L"D:P(A;;FA;;;OW)", SDDL_REVISION_1, &raw, nullptr);
    const std::unique_ptr<void, decltype(&LocalFree)> descriptor(raw, &LocalFree);
    if (!converted) throw std::runtime_error("Cannot create private file permissions");
    SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), descriptor.get(), FALSE};
    const auto raw_handle = CreateFileW(path.c_str(), GENERIC_WRITE | WRITE_DAC, 0, &attributes,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (raw_handle == INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot open private file");
    const std::unique_ptr<void, decltype(&CloseHandle)> handle(raw_handle, &CloseHandle);

    // CreateFile ignores supplied permissions on an existing file. Protect it before writing
    // any secret, including when replacing an empty file left by an interrupted write.
    BOOL present = FALSE, defaulted = FALSE;
    PACL dacl = nullptr;
    if (!GetSecurityDescriptorDacl(descriptor.get(), &present, &dacl, &defaulted) || !present || !dacl
        || SetSecurityInfo(handle.get(), SE_FILE_OBJECT,
            DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
            nullptr, nullptr, dacl, nullptr) != ERROR_SUCCESS) {
        throw std::runtime_error("Cannot restrict private file permissions");
    }
    DWORD written = 0;
    if (!WriteFile(handle.get(), contents.data(), static_cast<DWORD>(contents.size()), &written, nullptr)
        || written != contents.size()) throw std::runtime_error("Cannot write private file");
}
}
#endif
