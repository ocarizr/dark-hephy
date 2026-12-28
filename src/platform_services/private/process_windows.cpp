#ifdef _WIN32
#include "windows_handle.hpp"
#include <algorithm>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/process.hpp>
#include <vector>

namespace dh::platform
{
namespace
{
using windows::Handle;
using windows::own_handle;

Error process_error(std::string_view message, DWORD status = GetLastError())
{
    return {ErrorCode::DependencyFailure,
            std::string(message) + " (Windows error " + std::to_string(status) + ")"};
}

Error process_path_error(std::string_view operation, const std::filesystem::path &path, DWORD status)
{
    const auto name = path_to_utf8(path);
    const auto *text = name.value_if();
    return process_error(text ? std::string(operation) + *text : std::string(operation), status);
}

Result<std::wstring> child_environment(const ProcessContext &context)
{
    if (context.environment.empty() && context.inherit_environment)
    {
        return Result<std::wstring>::success();
    }

    std::unique_ptr<wchar_t, decltype(&FreeEnvironmentStringsW)> inherited(
        context.inherit_environment ? GetEnvironmentStringsW() : nullptr, &FreeEnvironmentStringsW);
    if (context.inherit_environment && !inherited)
    {
        return Result<std::wstring>::failure(process_error("Could not read the process environment"));
    }

    std::vector<std::wstring> entries;
    for (const auto *entry = inherited.get(); context.inherit_environment && *entry;)
    {
        const std::wstring_view value(entry);
        entries.emplace_back(value);
        entry += value.size() + 1;
    }

    for (const auto &[name, path] : context.environment)
    {
        auto converted = path_from_utf8(name);
        if (!converted)
        {
            return Result<std::wstring>::failure(
                {ErrorCode::InvalidInput, "Cannot decode child environment name"});
        }

        const auto key = converted.value_if()->native() + L'=';
        std::erase_if(entries, [&](const std::wstring &entry) {
            return entry.size() >= key.size() &&
                   CompareStringOrdinal(entry.c_str(), static_cast<int>(key.size()), key.c_str(),
                                        static_cast<int>(key.size()), TRUE) == CSTR_EQUAL;
        });
        entries.push_back(key + path.native());
    }

    std::ranges::sort(entries, [](const std::wstring &left, const std::wstring &right) {
        return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_LESS_THAN;
    });
    std::wstring block;
    for (const auto &entry : entries)
    {
        block += entry;
        block += L'\0';
    }

    if (block.empty())
    {
        block.push_back(L'\0');
    }

    return Result<std::wstring>::success(std::move(block));
}

Result<std::wstring> command_line(const ProcessRequest &request)
{
    auto command = quote_windows_argument(request.executable.native());
    for (const auto &argument : request.arguments)
    {
        auto converted = path_from_utf8(argument);
        if (!converted)
        {
            return Result<std::wstring>::failure({ErrorCode::InvalidInput, "Cannot decode child argument"});
        }

        command += L" " + quote_windows_argument(converted.value_if()->native());
    }

    if (!request.windows_command_tail.empty())
    {
        auto converted = path_from_utf8(request.windows_command_tail);
        if (!converted)
        {
            return Result<std::wstring>::failure(
                {ErrorCode::InvalidInput, "Cannot decode child command tail"});
        }

        command += L' ' + converted.value_if()->native();
    }

    return Result<std::wstring>::success(std::move(command));
}

class StartupAttributes
{
  public:
    StartupAttributes() = default;
    StartupAttributes(const StartupAttributes &) = delete;
    StartupAttributes &operator=(const StartupAttributes &) = delete;

    ~StartupAttributes()
    {
        if (list_)
        {
            DeleteProcThreadAttributeList(list_);
        }
    }

    Result<void> initialize(DWORD attributes)
    {
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, attributes, 0, &bytes);
        if (!bytes)
        {
            return Result<void>::failure(process_error("Could not initialize child handle list"));
        }

        storage_.resize(bytes);
        const auto candidate = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage_.data());
        if (!InitializeProcThreadAttributeList(candidate, attributes, 0, &bytes))
        {
            return Result<void>::failure(process_error("Could not initialize child handle list"));
        }

        list_ = candidate;
        return Result<void>::success();
    }

    Result<void> set(DWORD_PTR attribute, void *value, size_t size)
    {
        if (!UpdateProcThreadAttribute(list_, 0, attribute, value, size, nullptr, nullptr))
        {
            return Result<void>::failure(process_error("Could not configure child handle list"));
        }

        return Result<void>::success();
    }

    LPPROC_THREAD_ATTRIBUTE_LIST get() const
    {
        return list_;
    }

  private:
    std::vector<std::byte> storage_;
    LPPROC_THREAD_ATTRIBUTE_LIST list_ = nullptr;
};

class Streams
{
  public:
    explicit Streams(HANDLE job) : job_(job)
    {
    }

    Result<void> initialize(const ProcessRequest &request)
    {
        const bool discard = request.output == ProcessOutput::Discard;
        const bool redirect = discard || !request.log.empty();
        if (redirect)
        {
            auto opened = open(request, discard);
            if (!opened)
            {
                return opened;
            }
        }

        auto initialized = attributes_.initialize(redirect ? 2 : 1);
        if (!initialized)
        {
            return initialized;
        }

        auto assigned = attributes_.set(PROC_THREAD_ATTRIBUTE_JOB_LIST, &job_, sizeof(job_));
        if (!assigned)
        {
            return assigned;
        }

        if (redirect)
        {
            auto inherited = attributes_.set(PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles_.data(),
                                             handles_.size() * sizeof(HANDLE));
            if (!inherited)
            {
                return inherited;
            }
        }

        info.StartupInfo.cb = sizeof(info);
        info.lpAttributeList = attributes_.get();
        return Result<void>::success();
    }

    Error discard_unstarted_log(const ProcessRequest &request, Error error)
    {
        close_child_handles();
        if (created_log_ && !DeleteFileW(request.log.c_str()))
        {
            const auto status = GetLastError();
            error.message +=
                "; could not remove the unstarted process log (Windows error " + std::to_string(status) + ")";
        }

        return error;
    }

    void close_child_handles()
    {
        writer_.reset();
        input_.reset();
        capture_.reset();
    }

    STARTUPINFOEXW info{};
    Handle reader;

  private:
    Result<void> open(const ProcessRequest &request, bool discard)
    {
        SECURITY_ATTRIBUTES inheritable{sizeof(inheritable), nullptr, TRUE};
        constexpr DWORD shared = FILE_SHARE_READ | FILE_SHARE_WRITE;
        capture_ = own_handle(CreateFileW(
            discard ? L"NUL" : request.log.c_str(), GENERIC_WRITE, discard ? shared : FILE_SHARE_READ,
            &inheritable, discard ? OPEN_EXISTING : CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!capture_)
        {
            const auto status = GetLastError();
            return Result<void>::failure(
                discard ? process_error("Could not discard private process streams", status)
                        : process_path_error("Could not create process log ", request.log, status));
        }

        created_log_ = !discard;
        if (discard)
        {
            input_ =
                own_handle(CreateFileW(request.private_input.empty() ? L"NUL" : request.private_input.c_str(),
                                       GENERIC_READ, request.private_input.empty() ? shared : FILE_SHARE_READ,
                                       &inheritable, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
            if (!input_)
            {
                return Result<void>::failure(process_error("Could not discard private process streams"));
            }
        }

        if (!request.private_response.empty())
        {
            auto pipe = open_pipe(inheritable);
            if (!pipe)
            {
                return pipe;
            }
        }

        configure();
        return Result<void>::success();
    }

    Result<void> open_pipe(SECURITY_ATTRIBUTES &attributes)
    {
        HANDLE read = nullptr;
        HANDLE write = nullptr;
        if (!CreatePipe(&read, &write, &attributes, 0))
        {
            return Result<void>::failure(process_error("Could not open the private process response pipe"));
        }

        reader = own_handle(read);
        writer_ = own_handle(write);
        if (!SetHandleInformation(reader.get(), HANDLE_FLAG_INHERIT, 0))
        {
            return Result<void>::failure(process_error("Could not open the private process response pipe"));
        }

        return Result<void>::success();
    }

    void configure()
    {
        auto &startup = info.StartupInfo;
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = input_.get();
        startup.hStdOutput = writer_ ? writer_.get() : capture_.get();
        startup.hStdError = capture_.get();
        handles_.push_back(capture_.get());
        if (writer_)
        {
            handles_.push_back(writer_.get());
        }

        if (input_)
        {
            handles_.push_back(input_.get());
        }
    }

    Handle input_;
    Handle capture_;
    Handle writer_;
    std::vector<HANDLE> handles_;
    HANDLE job_;
    bool created_log_ = false;
    StartupAttributes attributes_;
};

Result<Handle> make_job()
{
    auto job = own_handle(CreateJobObjectW(nullptr, nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job ||
        !SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
    {
        return Result<Handle>::failure(process_error("Could not create process job"));
    }

    return Result<Handle>::success(std::move(job));
}

Result<bool> job_empty(HANDLE job)
{
    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting{};
    if (!QueryInformationJobObject(job, JobObjectBasicAccountingInformation, &accounting, sizeof(accounting),
                                   nullptr))
    {
        return Result<bool>::failure(process_error("Failed waiting for process job"));
    }

    return Result<bool>::success(accounting.ActiveProcesses == 0);
}

class ProcessTree
{
  public:
    ProcessTree(Handle job, Handle process, std::span<std::byte> response)
        : job(std::move(job)), process(std::move(process)), response_(response)
    {
    }

    ~ProcessTree()
    {
        if (job)
        {
            std::ranges::fill(response_, std::byte{});
            job.reset(); // KILL_ON_JOB_CLOSE also applies if explicit termination failed.
            WaitForSingleObject(process.get(), INFINITE);
        }
    }

    Error stop(Error error) const
    {
        if (!TerminateJobObject(job.get(), 1))
        {
            const auto status = GetLastError();
            error.message +=
                "; could not terminate the process job (Windows error " + std::to_string(status) + ")";
            return error;
        }

        for (;;)
        {
            auto empty = job_empty(job.get());
            if (auto *failure = empty.error_if())
            {
                error.message += "; " + failure->message;
                return error;
            }

            if (*empty.value_if())
            {
                return error;
            }

            Sleep(1);
        }
    }

    Handle job;
    Handle process;

  private:
    std::span<std::byte> response_;
};

Result<void> read_response(HANDLE reader, std::span<std::byte> response, size_t &received)
{
    DWORD available = 0;
    if (!PeekNamedPipe(reader, nullptr, 0, nullptr, &available, nullptr))
    {
        const auto status = GetLastError();
        if (status != ERROR_BROKEN_PIPE)
        {
            auto error = process_error("Cannot inspect the private process response pipe", status);
            return Result<void>::failure({ErrorCode::IoFailure, std::move(error.message)});
        }
    }

    if (!available)
    {
        return Result<void>::success();
    }

    if (available >= response.size() - received)
    {
        return Result<void>::failure({ErrorCode::IoFailure, "Private process response exceeds its limit"});
    }

    DWORD count = 0;
    if (!ReadFile(reader, response.data() + received, available, &count, nullptr))
    {
        auto error = process_error("Cannot read the private process response pipe");
        return Result<void>::failure({ErrorCode::IoFailure, std::move(error.message)});
    }

    if (count != available)
    {
        return Result<void>::failure({ErrorCode::IoFailure, "Incomplete private process response"});
    }

    received += count;
    return Result<void>::success();
}

Result<int> read_exit(const ProcessRequest &request, HANDLE process, HANDLE reader, size_t &received)
{
    if (reader)
    {
        auto read = read_response(reader, request.private_response, received);
        if (auto *error = read.error_if())
        {
            return Result<int>::failure(std::move(*error));
        }

        if (!received && !request.allow_empty_response)
        {
            return Result<int>::failure({ErrorCode::IoFailure, "Process returned no private response"});
        }
    }

    DWORD code = 0;
    if (!GetExitCodeProcess(process, &code))
    {
        return Result<int>::failure(process_error("Cannot read the process exit status"));
    }

    return Result<int>::success(static_cast<int>(code));
}

Result<int> wait_for_exit(const ProcessRequest &request, ProcessTree &tree, HANDLE reader)
{
    const auto deadline = MonotonicClock::now() + request.timeout;
    constexpr DWORD poll_interval = 10;
    size_t received = 0;
    for (;;)
    {
        const auto waited = WaitForSingleObject(tree.process.get(), poll_interval);
        if (waited != WAIT_TIMEOUT && waited != WAIT_OBJECT_0)
        {
            return Result<int>::failure(tree.stop(process_error("Failed waiting for process")));
        }

        if (request.context.cancelled && request.context.cancelled())
        {
            return Result<int>::failure(tree.stop({ErrorCode::Cancelled, "Run cancelled"}));
        }

        if (request.timeout.count() && MonotonicClock::now() >= deadline)
        {
            return Result<int>::failure(tree.stop({ErrorCode::Unavailable, "Process timed out"}));
        }

        if (reader)
        {
            auto read = read_response(reader, request.private_response, received);
            if (auto *error = read.error_if())
            {
                return Result<int>::failure(tree.stop(std::move(*error)));
            }
        }

        if (waited == WAIT_TIMEOUT)
        {
            continue;
        }

        auto empty = job_empty(tree.job.get());
        if (auto *error = empty.error_if())
        {
            return Result<int>::failure(tree.stop(std::move(*error)));
        }

        if (*empty.value_if())
        {
            auto result = read_exit(request, tree.process.get(), reader, received);
            if (result)
            {
                tree.job.reset();
            }

            return result;
        }

        Sleep(poll_interval);
    }
}

Result<int> start_process(const ProcessRequest &request, std::wstring &environment, std::wstring &command)
{
    auto job = make_job();
    if (auto *error = job.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    const auto directory = request.directory.empty() ? request.log.parent_path() : request.directory;
    Streams streams(job.value_if()->get());
    auto initialized = streams.initialize(request);
    if (auto *error = initialized.error_if())
    {
        return Result<int>::failure(streams.discard_unstarted_log(request, std::move(*error)));
    }

    const bool redirect = streams.info.StartupInfo.dwFlags == STARTF_USESTDHANDLES;
    const bool discard = request.output == ProcessOutput::Discard;
    const DWORD flags = EXTENDED_STARTUPINFO_PRESENT |
                        (environment.empty() ? 0 : CREATE_UNICODE_ENVIRONMENT) |
                        (discard ? CREATE_NO_WINDOW : 0);
    PROCESS_INFORMATION native{};
    if (!CreateProcessW(request.executable.c_str(), command.data(), nullptr, nullptr, redirect, flags,
                        environment.empty() ? nullptr : environment.data(),
                        directory.empty() ? nullptr : directory.c_str(), &streams.info.StartupInfo, &native))
    {
        const auto status = GetLastError();
        return Result<int>::failure(streams.discard_unstarted_log(
            request, process_path_error("Could not start ", request.executable, status)));
    }

    ProcessTree tree(std::move(*job.value_if()), own_handle(native.hProcess), request.private_response);
    auto thread = own_handle(native.hThread);
    streams.close_child_handles();
    return wait_for_exit(request, tree, streams.reader.get());
}
} // namespace

Result<int> run_process(const ProcessRequest &request)
{
    if (request.context.cancelled && request.context.cancelled())
    {
        return Result<int>::failure({ErrorCode::Cancelled, "Run cancelled"});
    }

    if ((!request.private_response.empty() || !request.private_input.empty()) &&
        (request.output != ProcessOutput::Discard || !request.log.empty() || request.timeout.count() == 0))
    {
        return Result<int>::failure(
            {ErrorCode::InvalidInput,
             "Private process responses require a timeout and discarded diagnostic streams"});
    }

    auto environment = child_environment(request.context);
    if (auto *error = environment.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    auto command = command_line(request);
    if (auto *error = command.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    return start_process(request, *environment.value_if(), *command.value_if());
}
} // namespace dh::platform
#endif
