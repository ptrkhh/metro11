#pragma once
#include <windows.h>
#include <sddl.h>
#include <filesystem>
#include <system_error>
#include "check.h"

// What `f` returns while Windows refuses even to say whether `file` is there, although its folder can still be written to:
// nothing may be done with the file, and its folder may not be listed. No administrator is needed (an owner can always set
// this back), and it is set back before this returns, so a failing test leaves nothing that can't be deleted.
inline void SetDacl(const std::filesystem::path& p, const wchar_t* sddl) {
    PSECURITY_DESCRIPTOR sd = nullptr;
    CHECK(ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl, SDDL_REVISION_1, &sd, nullptr));
    CHECK(SetFileSecurityW(p.c_str(), DACL_SECURITY_INFORMATION, sd));
    LocalFree(sd);
}

template <class F>
auto WhileDenied(const std::filesystem::path& file, F f) {
    SetDacl(file, L"D:P");
    SetDacl(file.parent_path(), L"D:P(A;;0x1f01fe;;;OW)");   // all but FILE_LIST_DIRECTORY
    std::error_code ec;
    const bool unsure = !std::filesystem::exists(file, ec) && ec;
    const auto result = f();
    SetDacl(file.parent_path(), L"D:P(A;OICI;FA;;;OW)");
    SetDacl(file, L"D:P(A;;FA;;;OW)");
    CHECK(unsure);   // else this shows nothing
    return result;
}
