// Domain: test-support
#pragma once
#include <filesystem>
#ifdef _WIN32
#include <windows.h>
#include <aclapi.h>
#include <memory>
#endif

namespace odeum_test {
inline bool owner_only_file(const std::filesystem::path& path) {
#ifdef _WIN32
    PSECURITY_DESCRIPTOR raw = nullptr;
    PACL dacl = nullptr;
    auto filename = path.wstring();
    const auto result = GetNamedSecurityInfoW(filename.data(), SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION, nullptr, nullptr, &dacl, nullptr, &raw);
    const std::unique_ptr<void, decltype(&LocalFree)> descriptor(raw, &LocalFree);
    if (result != ERROR_SUCCESS || !dacl || dacl->AceCount != 1) return false;
    SECURITY_DESCRIPTOR_CONTROL control = 0;
    DWORD revision = 0;
    if (!GetSecurityDescriptorControl(descriptor.get(), &control, &revision)
        || !(control & SE_DACL_PROTECTED)) return false;
    void* ace = nullptr;
    if (!GetAce(dacl, 0, &ace)) return false;
    const auto allowed = static_cast<ACCESS_ALLOWED_ACE*>(ace);
    if (allowed->Header.AceType != ACCESS_ALLOWED_ACE_TYPE
        || allowed->Header.AceSize < sizeof(ACCESS_ALLOWED_ACE)) return false;
    return allowed->Mask == FILE_ALL_ACCESS && IsValidSid(&allowed->SidStart)
        && IsWellKnownSid(&allowed->SidStart, WinCreatorOwnerRightsSid);
#else
    return (std::filesystem::status(path).permissions()
        & (std::filesystem::perms::group_all | std::filesystem::perms::others_all)) == std::filesystem::perms::none;
#endif
}
}
