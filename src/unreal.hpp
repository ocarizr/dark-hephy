#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace dh
{
inline constexpr auto unreal_provider = "unreal";
inline constexpr auto unreal_project_extension = ".uproject";

struct UnrealTools
{
    std::filesystem::path editor, dotnet, automation;
};

UnrealTools locate(const std::filesystem::path &root);
std::vector<std::string> package_arguments(const std::string &project, const std::string &archive,
                                           const std::string &platform);
int execute(const UnrealTools &tools, const std::string &step, const std::filesystem::path &project,
            const std::filesystem::path &output);
} // namespace dh
