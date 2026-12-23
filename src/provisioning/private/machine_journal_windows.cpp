#include "machine_security_windows.hpp"
#include <bit>
#include <cstdint>
#include <platform_contracts/windows_observation.hpp>

namespace dh::provisioning
{
namespace fs = std::filesystem;

namespace
{
using namespace detail::windows;
constexpr unsigned poll_ms = 50;
constexpr wchar_t recovery_key[] = L"SOFTWARE\\DarkHephy.ManagedMachine.v1";
constexpr wchar_t recovery_value[] = L"Recovery";
constexpr wchar_t recovery_security[] = L"O:BAG:BAD:P(A;;KA;;;SY)(A;;KA;;;BA)(A;;KR;;;AU)";

class MachineLock
{
  public:
    Result<void> acquire(const wchar_t *name, bool protected_lock, const Cancellation &stop)
    {
        auto descriptor_result = protected_lock ? administrator_descriptor() : Result<Local>::success();
        if (auto *error = descriptor_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &descriptor = *descriptor_result.value_if();

        SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), descriptor.get(), FALSE};
        mutex.reset(CreateMutexW(protected_lock ? &attributes : nullptr, FALSE, name));
        if (!mutex)
        {
            return Result<void>::failure(win_error("Cannot open the managed installation lock"));
        }

        if (protected_lock)
        {
            auto acl_result = verify_acl(mutex.get(), SE_KERNEL_OBJECT,
                                         WRITE_OWNER | WRITE_DAC | DELETE | GENERIC_ALL | GENERIC_WRITE |
                                             MUTEX_MODIFY_STATE);
            if (auto *error = acl_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        for (;;)
        {
            auto active_result = detail::check_cancellation(stop);
            if (auto *error = active_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            const auto wait = WaitForSingleObject(mutex.get(), poll_ms);
            if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED)
            {
                locked = true;
                return Result<void>::success();
            }

            if (wait != WAIT_TIMEOUT)
            {
                return Result<void>::failure(win_error("Cannot wait for the managed installation lock"));
            }
        }
    }

    Result<void> release()
    {
        locked = false;
        if (!ReleaseMutex(mutex.get()))
        {
            return Result<void>::failure(win_error("Cannot release the managed installation lock"));
        }

        return Result<void>::success();
    }

    ~MachineLock()
    {
        if (locked)
        {
            ReleaseMutex(mutex.get());
        }
    }

  private:
    Handle mutex;
    bool locked{};
};

Result<detail::MachineBoot> windows_boot()
{
    // The loader advances KUSER_SHARED_DATA.BootId on boot attempts. The boot
    // environment GUID can survive a full Windows restart on a Hyper-V guest.
    constexpr std::uintptr_t user_shared_data = 0x7ffe0000;
    constexpr std::uintptr_t boot_id_offset = 0x2c4;
    constexpr ULONG boot_information_class = 90;
    constexpr ULONGLONG resumed_boot_flags = (1ull << 1) | (1ull << 2);

    struct BootInformation
    {
        GUID identifier;
        ULONG firmware;
        ULONGLONG flags;
    };

    using QuerySystemInformation = LONG(NTAPI *)(ULONG, void *, ULONG, ULONG *);
    const auto module = GetModuleHandleW(L"ntdll.dll");
    const auto symbol = module ? GetProcAddress(module, "NtQuerySystemInformation") : nullptr;
    const auto query = std::bit_cast<QuerySystemInformation>(symbol);
    BootInformation boot{};
    ULONG size{};
    const auto status = query ? query(boot_information_class, &boot, sizeof boot, &size) : -1L;
    if (status != 0 || size != sizeof boot)
    {
        return Result<detail::MachineBoot>::failure(
            {ErrorCode::Unavailable, "Cannot verify the Windows boot identity. Inspect the worker"});
    }

    const auto id = std::bit_cast<detail::MachineBootId>(boot.identifier);
    if (id == detail::MachineBootId{})
    {
        return Result<detail::MachineBoot>::failure(
            {ErrorCode::Unavailable, "Windows returned an empty boot identity. Inspect the worker"});
    }

    const auto sequence = *reinterpret_cast<const volatile ULONG *>(user_shared_data + boot_id_offset);
    if (sequence == 0)
    {
        return Result<detail::MachineBoot>::failure(
            {ErrorCode::Unavailable, "Windows returned an empty boot sequence. Inspect the worker"});
    }

    return Result<detail::MachineBoot>::success(
        detail::MachineBoot{id, sequence, (boot.flags & resumed_boot_flags) == 0});
}

class CloseRegistryKey
{
  public:
    void operator()(HKEY key) const
    {
        RegCloseKey(key);
    }
};

class MachineJournal
{
  public:
    Result<void> open(bool write)
    {
        HKEY opened{};
        const auto rights = KEY_READ | KEY_WOW64_64KEY | (write ? KEY_SET_VALUE : 0);
        const auto result =
            RegOpenKeyExW(HKEY_LOCAL_MACHINE, recovery_key, REG_OPTION_OPEN_LINK, rights, &opened);
        if (result == ERROR_FILE_NOT_FOUND)
        {
            return Result<void>::success();
        }

        auto status_result = check_status(result, "Cannot open the managed installation recovery key");
        if (auto *error = status_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        key.reset(opened);
        return verify_key();
    }

    Result<std::optional<detail::MachineRecovery>> read() const
    {
        if (!key)
        {
            return Result<std::optional<detail::MachineRecovery>>::success();
        }

        detail::MachineRecoveryData data{};
        DWORD type{};
        DWORD size = sizeof data;
        const auto result = RegQueryValueExW(key.get(), recovery_value, nullptr, &type,
                                             reinterpret_cast<BYTE *>(data.data()), &size);
        if (result == ERROR_FILE_NOT_FOUND)
        {
            return Result<std::optional<detail::MachineRecovery>>::success();
        }

        if (result != ERROR_MORE_DATA)
        {
            auto status_result = check_status(result, "Cannot read managed installation recovery state");
            if (auto *error = status_result.error_if())
            {
                return Result<std::optional<detail::MachineRecovery>>::failure(std::move(*error));
            }
        }

        if (result == ERROR_MORE_DATA || type != REG_BINARY || size > sizeof data ||
            size % sizeof(data[0]) != 0)
        {
            return Result<std::optional<detail::MachineRecovery>>::failure(
                {ErrorCode::DependencyFailure,
                 "Managed installation recovery state is invalid. Quarantine and inspect the worker"});
        }

        auto decoded_result = detail::decode_machine_recovery(std::span(data).first(size / sizeof(data[0])));
        if (auto *error = decoded_result.error_if())
        {
            return Result<std::optional<detail::MachineRecovery>>::failure(std::move(*error));
        }

        return Result<std::optional<detail::MachineRecovery>>::success(std::move(*decoded_result.value_if()));
    }

    Result<void> save(const detail::MachineRecovery &record)
    {
        if (!key)
        {
            auto created_result = create();
            if (auto *error = created_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        const auto &boot = record.boot;
        const detail::MachineRecoveryData data{detail::recovery_schema,
                                               static_cast<unsigned long>(record.state),
                                               boot[0],
                                               boot[1],
                                               boot[2],
                                               boot[3],
                                               record.restart_code,
                                               record.components,
                                               record.boot_sequence};
        auto saved_result =
            check_status(RegSetValueExW(key.get(), recovery_value, 0, REG_BINARY,
                                        reinterpret_cast<const BYTE *>(data.data()), sizeof data),
                         "Cannot save managed installation recovery state");
        if (auto *error = saved_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return flush();
    }

    Result<void> clear()
    {
        auto cleared_result = check_status(RegDeleteValueW(key.get(), recovery_value),
                                           "Cannot clear managed installation recovery state");
        if (auto *error = cleared_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return flush();
    }

  private:
    std::unique_ptr<std::remove_pointer_t<HKEY>, CloseRegistryKey> key;

    static Result<void> check_status(LSTATUS result, std::string_view message)
    {
        if (result != ERROR_SUCCESS)
        {
            return Result<void>::failure(win_error(message, static_cast<DWORD>(result)));
        }

        return Result<void>::success();
    }

    Result<void> create()
    {
        PSECURITY_DESCRIPTOR raw{};
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(recovery_security, SDDL_REVISION_1, &raw,
                                                                  nullptr))
        {
            return Result<void>::failure(win_error("Cannot create the managed installation recovery ACL"));
        }

        const Local descriptor(raw);
        SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), descriptor.get(), FALSE};
        HKEY opened{};
        auto created_result = check_status(
            RegCreateKeyExW(HKEY_LOCAL_MACHINE, recovery_key, 0, nullptr, REG_OPTION_NON_VOLATILE,
                            KEY_READ | KEY_SET_VALUE | KEY_WOW64_64KEY, &attributes, &opened, nullptr),
            "Cannot create the managed installation recovery key");
        if (auto *error = created_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        key.reset(opened);
        return verify_key();
    }

    Result<void> verify_key() const
    {
        constexpr DWORD writes = GENERIC_ALL | GENERIC_WRITE | WRITE_DAC | WRITE_OWNER | DELETE |
                                 KEY_SET_VALUE | KEY_CREATE_SUB_KEY | KEY_CREATE_LINK;
        auto acl_result = verify_acl(key.get(), SE_REGISTRY_KEY, writes);
        if (auto *error = acl_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        // Reject a preexisting symbolic-link key, including a broken target.
        DWORD size{};
        const auto link = RegQueryValueExW(key.get(), L"SymbolicLinkValue", nullptr, nullptr, nullptr, &size);
        if (link != ERROR_FILE_NOT_FOUND)
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure,
                 "Managed installation recovery key is conflicting. Quarantine and inspect the worker"});
        }

        return Result<void>::success();
    }

    Result<void> flush() const
    {
        return check_status(RegFlushKey(key.get()), "Cannot commit managed installation recovery state");
    }
};

} // namespace

Result<void> detail::with_machine_journal(bool write,
                                          const std::function<Result<void>(const MachineJournalPort &)> &work)
{
    MachineJournal journal;
    auto opened_result = journal.open(write);
    if (auto *error = opened_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return work({[&] { return journal.read(); },
                 [&](const MachineRecovery &record) { return journal.save(record); },
                 [&] { return journal.clear(); }});
}

Result<void> detail::with_machine_install_lock(const wchar_t *name, bool protected_lock,
                                               const Cancellation &stop,
                                               const std::function<Result<void>()> &work)
{
    MachineLock lock;
    auto locked_result = lock.acquire(name, protected_lock, stop);
    if (auto *error = locked_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto active = check_cancellation(stop);
    auto result = active ? work() : std::move(active);
    auto release = lock.release();
    if (auto *error = result.error_if())
    {
        if (const auto *cleanup = release.error_if())
        {
            error->message += "; " + cleanup->message;
        }

        return result;
    }

    return release;
}

Result<detail::MachineBoot> detail::current_machine_boot()
{
    return windows_boot();
}

std::optional<Unavailable> detail::machine_install_host_blocker()
{
    if (platform::windows_host() != platform::WindowsHost::X64)
    {
        return Unavailable{Failure::Unavailable, "Managed machine installation requires native Windows x64"};
    }

    return {};
}

Result<bool> has_machine_install_authority()
{
    HANDLE raw_token{};
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &raw_token))
    {
        return Result<bool>::failure(win_error("Cannot query the worker token"));
    }

    const Handle token(raw_token);
    TOKEN_ELEVATION elevation{};
    DWORD size{};
    if (!GetTokenInformation(token.get(), TokenElevation, &elevation, sizeof elevation, &size))
    {
        return Result<bool>::failure(win_error("Cannot query the worker token elevation"));
    }

    BYTE administrators[SECURITY_MAX_SID_SIZE]{};
    size = sizeof administrators;
    BOOL member{};
    if (!CreateWellKnownSid(WinBuiltinAdministratorsSid, nullptr, administrators, &size) ||
        !CheckTokenMembership(nullptr, administrators, &member))
    {
        return Result<bool>::failure(win_error("Cannot query worker administrator membership"));
    }

    return Result<bool>::success(elevation.TokenIsElevated != 0 && member != FALSE);
}
} // namespace dh::provisioning
