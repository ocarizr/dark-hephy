#pragma once
#include <chrono>
#include <filesystem>
#include <optional>
#include <result/result.hpp>
#include <system_error>

namespace dh::platform
{
Result<void> binary_stdout();

using MonotonicClock = std::chrono::steady_clock;
using WallClock = std::chrono::system_clock;

// A CLI process installs these handlers once, before dispatching cancellable work.
Result<void> watch_cancellation();
bool cancellation_requested() noexcept;
enum class WindowsExecutable
{
    X86,
    X64,
};

Result<std::optional<WindowsExecutable>> windows_executable(const std::filesystem::path &path);
// Applies the host-specific I/O spelling to an absolute, normalized path.
std::filesystem::path native_path_for_io(const std::filesystem::path &path);
std::string_view executable_suffix();
Result<bool> executable_file(const std::filesystem::path &path);

// A same-volume rename with the host's durable directory-entry semantics.
std::error_code move_file(const std::filesystem::path &from, const std::filesystem::path &to, bool replace);
} // namespace dh::platform
