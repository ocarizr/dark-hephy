#pragma once
#include "provisioning_detail.hpp"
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

[[noreturn]] inline void win_error(std::string_view operation, DWORD code = GetLastError())
{
    throw Error(Failure::Unavailable,
                std::string(operation) + " (Windows error " + std::to_string(code) + ")");
}

inline Handle file_handle(HANDLE value, std::string_view operation)
{
    if (value == INVALID_HANDLE_VALUE)
    {
        win_error(operation);
    }

    return Handle(value);
}

inline Local administrator_descriptor()
{
    PSECURITY_DESCRIPTOR descriptor{};
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(administrator_security, SDDL_REVISION_1,
                                                              &descriptor, nullptr))
    {
        win_error("Cannot create the administrator security descriptor");
    }

    return Local(descriptor);
}

inline bool trusted_sid(PSID sid)
{
    return sid &&
           (IsWellKnownSid(sid, WinLocalSystemSid) || IsWellKnownSid(sid, WinBuiltinAdministratorsSid));
}

inline void verify_acl(HANDLE handle, SE_OBJECT_TYPE type, DWORD writes)
{
    PSID owner{};
    PACL dacl{};
    PSECURITY_DESCRIPTOR descriptor{};
    const auto result = GetSecurityInfo(handle, type, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
                                        &owner, nullptr, &dacl, nullptr, &descriptor);
    const Local allocation(descriptor);
    if (result != ERROR_SUCCESS)
    {
        win_error("Cannot inspect the managed input ACL", result);
    }

    if (!dacl || !trusted_sid(owner))
    {
        throw Error(Failure::Denied,
                    "Managed inputs must be owned by Administrators or SYSTEM and have a DACL");
    }

    for (DWORD index = 0; index < dacl->AceCount; ++index)
    {
        void *entry{};
        if (!GetAce(dacl, index, &entry))
        {
            win_error("Cannot read a managed input access entry");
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

        throw Error(Failure::Denied, "Only Administrators and SYSTEM may modify managed inputs");
    }
}
} // namespace dh::provisioning::detail::windows
