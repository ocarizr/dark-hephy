#pragma once
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>

namespace dh::platform
{
class ExclusiveFileLock
{
  public:
    ~ExclusiveFileLock();
    ExclusiveFileLock(const ExclusiveFileLock &) = delete;
    ExclusiveFileLock &operator=(const ExclusiveFileLock &) = delete;

    // Opens a persistent lock file without following the terminal link.
    // Contention and open errors return an empty lock and a native error code.
    static std::unique_ptr<ExclusiveFileLock> try_open(const std::filesystem::path &path,
                                                       std::error_code &error);

  private:
    struct State;
    explicit ExclusiveFileLock(std::unique_ptr<State> state);
    std::unique_ptr<State> state_;
};

std::string read_file(const std::filesystem::path &path, std::string_view open_failure);
} // namespace dh::platform
