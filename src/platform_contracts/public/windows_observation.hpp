#pragma once
#include <array>
#include <filesystem>
#include <optional>
#include <result/result.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace dh::platform
{
enum class RegistryHive
{
    Machine,
    User,
};

enum class RegistryString
{
    Literal,
    Expandable,
};

// Reads the 64-bit registry view. The caller chooses the keys and the diagnostic context.
Result<std::optional<std::wstring>> registry_string(RegistryHive hive, const std::wstring &key,
                                                    const wchar_t *name, RegistryString format,
                                                    std::string_view failure);
Result<std::vector<std::wstring>> registry_subkeys(RegistryHive hive, const std::wstring &key,
                                                   std::string_view failure);

enum class BinaryVersionResource
{
    File,
    Product,
};

std::optional<std::array<unsigned, 4>> windows_binary_version(const std::filesystem::path &path,
                                                              BinaryVersionResource resource);
enum class WindowsHost
{
    X64,
    Arm64,
    Unknown,
};

WindowsHost windows_host();
std::optional<std::filesystem::path> windows_system_directory();
bool readable_windows_path_without_reparse_point(const std::filesystem::path &path);
} // namespace dh::platform
