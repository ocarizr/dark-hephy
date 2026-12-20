#ifdef _WIN32
#include "windows_handle.hpp"
#include <algorithm>
#include <darkhephy/platform_contracts/effects.hpp>
#include <darkhephy/platform_contracts/paths.hpp>
#include <darkhephy/platform_contracts/process.hpp>
#include <stdexcept>
#include <vector>

namespace dh::platform
{
namespace
{
using windows::Handle;
using windows::own_handle;

std::wstring child_environment(const ProcessContext &context)
{
    if (context.environment.empty() && context.inherit_environment)
    {
        return {};
    }

    std::unique_ptr<wchar_t, decltype(&FreeEnvironmentStringsW)> inherited(GetEnvironmentStringsW(),
                                                                           &FreeEnvironmentStringsW);
    if (!inherited)
    {
        throw std::runtime_error("Could not read the process environment");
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
        const auto key = from_utf8(name).wstring() + L'=';
        std::erase_if(entries, [&](const std::wstring &entry) {
            return entry.size() >= key.size() &&
                   CompareStringOrdinal(entry.c_str(), static_cast<int>(key.size()), key.c_str(),
                                        static_cast<int>(key.size()), TRUE) == CSTR_EQUAL;
        });
        entries.push_back(key + path.wstring());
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

    return block;
}

std::wstring command_line(const ProcessRequest &request)
{
    auto command = quote_windows_argument(request.executable.native());
    for (const auto &argument : request.arguments)
    {
        command += L" " + quote_windows_argument(from_utf8(argument).wstring());
    }

    if (!request.windows_command_tail.empty())
    {
        command += L' ' + from_utf8(request.windows_command_tail).wstring();
    }

    return command;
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

    void initialize(DWORD attributes)
    {
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, attributes, 0, &bytes);
        storage_.resize(bytes);
        const auto candidate = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage_.data());
        if (!InitializeProcThreadAttributeList(candidate, attributes, 0, &bytes))
        {
            throw std::runtime_error("Could not initialize child handle list");
        }

        list_ = candidate;
    }

    void set(DWORD_PTR attribute, void *value, size_t size)
    {
        if (!UpdateProcThreadAttribute(list_, 0, attribute, value, size, nullptr, nullptr))
        {
            throw std::runtime_error("Could not configure child handle list");
        }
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
    Streams(const ProcessRequest &request, HANDLE job) : job_(job)
    {
        const bool discard = request.output == ProcessOutput::Discard;
        const bool redirect = discard || !request.log.empty();
        if (redirect)
        {
            open(request, discard);
        }

        attributes_.initialize(redirect ? 2 : 1);
        attributes_.set(PROC_THREAD_ATTRIBUTE_JOB_LIST, &job_, sizeof(job_));
        if (redirect)
        {
            attributes_.set(PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles_.data(),
                            handles_.size() * sizeof(HANDLE));
        }

        info.StartupInfo.cb = sizeof(info);
        info.lpAttributeList = attributes_.get();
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
    void open(const ProcessRequest &request, bool discard)
    {
        SECURITY_ATTRIBUTES inheritable{sizeof(inheritable), nullptr, TRUE};
        constexpr DWORD shared = FILE_SHARE_READ | FILE_SHARE_WRITE;
        capture_ = own_handle(CreateFileW(
            discard ? L"NUL" : request.log.c_str(), GENERIC_WRITE, discard ? shared : FILE_SHARE_READ,
            &inheritable, discard ? OPEN_EXISTING : CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (discard)
        {
            input_ =
                own_handle(CreateFileW(request.private_input.empty() ? L"NUL" : request.private_input.c_str(),
                                       GENERIC_READ, request.private_input.empty() ? shared : FILE_SHARE_READ,
                                       &inheritable, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
            if (!capture_ || !input_)
            {
                throw std::runtime_error("Could not discard private process streams");
            }
        }
        else if (!capture_)
        {
            throw std::runtime_error("Could not create process log " + request.log.string());
        }

        if (!request.private_response.empty())
        {
            open_pipe(inheritable);
        }

        configure();
    }

    void open_pipe(SECURITY_ATTRIBUTES &attributes)
    {
        HANDLE read = nullptr;
        HANDLE write = nullptr;
        if (!CreatePipe(&read, &write, &attributes, 0))
        {
            throw std::runtime_error("Could not open the private process response pipe");
        }

        reader = own_handle(read);
        writer_ = own_handle(write);
        if (!SetHandleInformation(reader.get(), HANDLE_FLAG_INHERIT, 0))
        {
            throw std::runtime_error("Could not open the private process response pipe");
        }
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
    StartupAttributes attributes_;
};

Handle make_job()
{
    auto job = own_handle(CreateJobObjectW(nullptr, nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job ||
        !SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
    {
        throw std::runtime_error("Could not create process job");
    }

    return job;
}

bool job_empty(HANDLE job)
{
    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting{};
    if (!QueryInformationJobObject(job, JobObjectBasicAccountingInformation, &accounting, sizeof(accounting),
                                   nullptr))
    {
        throw std::runtime_error("Failed waiting for process job");
    }

    return accounting.ActiveProcesses == 0;
}

void terminate_job(HANDLE job, HANDLE process)
{
    if (TerminateJobObject(job, 1))
    {
        WaitForSingleObject(process, INFINITE);
        while (!job_empty(job))
        {
            Sleep(1);
        }
    }
}

bool read_response(HANDLE reader, std::span<std::byte> response, size_t &received)
{
    DWORD available = 0;
    if (!PeekNamedPipe(reader, nullptr, 0, nullptr, &available, nullptr))
    {
        return GetLastError() == ERROR_BROKEN_PIPE;
    }

    if (!available)
    {
        return true;
    }

    DWORD count = 0;
    if (available >= response.size() - received ||
        !ReadFile(reader, response.data() + received, available, &count, nullptr) || count != available)
    {
        return false;
    }

    received += count;
    return true;
}

int wait_for_exit(const ProcessRequest &request, HANDLE process, HANDLE job, HANDLE reader)
{
    const auto deadline = MonotonicClock::now() + request.timeout;
    size_t received = 0;
    for (;;)
    {
        const bool cancelled = request.context.cancelled && request.context.cancelled();
        if (cancelled || (request.timeout.count() && MonotonicClock::now() >= deadline))
        {
            if (cancelled)
            {
                throw std::runtime_error("Run cancelled");
            }

            terminate_job(job, process);
            return 1;
        }

        if (reader && !read_response(reader, request.private_response, received))
        {
            terminate_job(job, process);
            return 1;
        }

        if (job_empty(job))
        {
            DWORD code = 1;
            WaitForSingleObject(process, INFINITE);
            if (reader && (!read_response(reader, request.private_response, received) ||
                           (!received && !request.allow_empty_response)))
            {
                return 1;
            }

            GetExitCodeProcess(process, &code);
            return static_cast<int>(code);
        }

        Sleep(10);
    }
}

void validate_private_streams(const ProcessRequest &request)
{
    const bool discard = request.output == ProcessOutput::Discard;
    if ((!request.private_response.empty() || !request.private_input.empty()) &&
        (!discard || !request.log.empty() || request.timeout.count() == 0))
    {
        throw std::invalid_argument(
            "Private process responses require a timeout and discarded diagnostic streams");
    }
}

int start_process(const ProcessRequest &request)
{
    const bool discard = request.output == ProcessOutput::Discard;
    auto environment = child_environment(request.context);
    auto command = command_line(request);
    auto job = make_job();
    Streams streams(request, job.get());
    const auto directory = request.directory.empty() ? request.log.parent_path() : request.directory;
    const bool redirect = streams.info.StartupInfo.dwFlags == STARTF_USESTDHANDLES;
    const DWORD flags = EXTENDED_STARTUPINFO_PRESENT |
                        (environment.empty() ? 0 : CREATE_UNICODE_ENVIRONMENT) |
                        (discard ? CREATE_NO_WINDOW : 0);
    PROCESS_INFORMATION native{};
    if (!CreateProcessW(request.executable.c_str(), command.data(), nullptr, nullptr, redirect, flags,
                        environment.empty() ? nullptr : environment.data(),
                        directory.empty() ? nullptr : directory.c_str(), &streams.info.StartupInfo, &native))
    {
        throw std::runtime_error("Could not start " + request.executable.string());
    }

    auto process = own_handle(native.hProcess);
    auto thread = own_handle(native.hThread);
    streams.close_child_handles();
    try
    {
        return wait_for_exit(request, process.get(), job.get(), streams.reader.get());
    }
    catch (...)
    {
        terminate_job(job.get(), process.get());
        throw;
    }
}
} // namespace

int run_process(const ProcessRequest &request)
{
    if (request.context.cancelled && request.context.cancelled())
    {
        throw std::runtime_error("Run cancelled");
    }

    validate_private_streams(request);
    return start_process(request);
}
} // namespace dh::platform
#endif
