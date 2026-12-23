#pragma once
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <result/result.hpp>
#include <span>
#include <string>
#include <string_view>

namespace dh::platform
{
struct ProcessContext
{
    std::map<std::string, std::filesystem::path, std::less<>> environment;
    std::function<bool()> cancelled;
    bool inherit_environment = true;
};

enum class ProcessOutput
{
    Inherit,
    Discard,
};

struct ProcessRequest
{
    const std::filesystem::path &executable;
    std::span<const std::string> arguments;
    const ProcessContext &context;
    std::filesystem::path log{};
    std::filesystem::path directory{};
    std::chrono::milliseconds timeout{};
    // Reserved for adapters that invoke a Windows command interpreter.
    std::string_view windows_command_tail{};
    ProcessOutput output = ProcessOutput::Inherit;
    // A bounded binary response. Reserve one byte for the caller's terminator.
    std::span<std::byte> private_response{};
    bool allow_empty_response = false;
    std::filesystem::path private_input{};
};

// Encodes one argument for the Windows CRT command-line parser.
std::wstring quote_windows_argument(std::wstring_view value);
Result<int> run_process(const ProcessRequest &request);

// Keep ownership for the duration of the supplied work. A checkpoint may cancel a wait.
Result<void> with_session_lock(std::wstring_view name, const std::function<Result<void>()> &checkpoint,
                               const std::function<Result<void>()> &work, std::string_view open_error,
                               std::string_view acquire_error);
Result<std::filesystem::path> system_command_interpreter();
Result<std::optional<std::string>> environment_value(std::string_view name);

// Read the CRT byte representation used by existing operator profile paths.
std::optional<std::string> environment_bytes(std::string_view name);
} // namespace dh::platform
