#pragma once
#include "setup_internals.hpp"
#include <aclapi.h>
#include <memory>
#include <sddl.h>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#pragma comment(lib, "advapi32.lib")

namespace dh::provisioning::detail::windows
{
inline constexpr wchar_t administrator_security[] = L"O:BAG:BAD:P(A;OICI;GA;;;SY)(A;OICI;GA;;;BA)";

struct CloseHandleDeleter
{
    void operator()(HANDLE value) const
    {
        CloseHandle(value);
    }
};

using Handle = std::unique_ptr<void, CloseHandleDeleter>;

struct FreeLocal
{
    void operator()(void *value) const
    {
        LocalFree(value);
    }
};

using Local = std::unique_ptr<void, FreeLocal>;

inline dh::Error win_error(std::string_view operation, DWORD code = GetLastError())
{
    return {ErrorCode::Unavailable, std::string(operation) + " (Windows error " + std::to_string(code) + ")"};
}

inline Result<Handle> file_handle(HANDLE value, std::string_view operation)
{
    if (value == INVALID_HANDLE_VALUE)
    {
        return Result<Handle>::failure(win_error(operation));
    }

    return Result<Handle>::success(Handle(value));
}

inline Result<Local> administrator_descriptor()
{
    PSECURITY_DESCRIPTOR descriptor{};
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(administrator_security, SDDL_REVISION_1,
                                                              &descriptor, nullptr))
    {
        return Result<Local>::failure(win_error("Cannot create the administrator security descriptor"));
    }

    return Result<Local>::success(Local(descriptor));
}

inline bool trusted_sid(PSID sid)
{
    return sid &&
           (IsWellKnownSid(sid, WinLocalSystemSid) || IsWellKnownSid(sid, WinBuiltinAdministratorsSid));
}

inline Result<void> verify_acl(HANDLE handle, SE_OBJECT_TYPE type, DWORD writes)
{
    PSID owner{};
    PACL dacl{};
    PSECURITY_DESCRIPTOR descriptor{};
    const auto result = GetSecurityInfo(handle, type, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
                                        &owner, nullptr, &dacl, nullptr, &descriptor);
    const Local allocation(descriptor);
    if (result != ERROR_SUCCESS)
    {
        return Result<void>::failure(win_error("Cannot inspect the managed input ACL", result));
    }

    if (!dacl || !trusted_sid(owner))
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput,
             "Managed inputs must be owned by Administrators or SYSTEM and have a DACL"});
    }

    for (DWORD index = 0; index < dacl->AceCount; ++index)
    {
        void *entry{};
        if (!GetAce(dacl, index, &entry))
        {
            return Result<void>::failure(win_error("Cannot read a managed input access entry"));
        }

        const auto &header = *static_cast<const ACE_HEADER *>(entry);
        if ((header.AceFlags & INHERIT_ONLY_ACE) || header.AceType == ACCESS_DENIED_ACE_TYPE)
        {
            continue;
        }

        if (header.AceType == ACCESS_ALLOWED_ACE_TYPE)
        {
            auto &allow = *static_cast<ACCESS_ALLOWED_ACE *>(entry);
            if (!(allow.Mask & writes) || trusted_sid(&allow.SidStart))
            {
                continue;
            }
        }

        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Only Administrators and SYSTEM may modify managed inputs"});
    }

    return Result<void>::success();
}
} // namespace dh::provisioning::detail::windows
