#pragma once
#include "workflow.hpp"
#include <filesystem>
#include <string>
#include <vector>

namespace dh
{
inline constexpr auto unreal_provider = "unreal";
inline constexpr auto unreal_project_extension = ".uproject";
// Advertise StrictPackage only after the package inventory verifier is implemented and qualified.
inline constexpr Capability unreal_capabilities[]{Capability::EditorBuild, Capability::AssetValidation,
                                                  Capability::AutomationTests,
                                                  Capability::DevelopmentPackage};
inline constexpr EngineAdapter unreal_adapter{unreal_provider, unreal_capabilities};

struct UnrealTools
{
    std::filesystem::path editor, dotnet, automation;
};

UnrealTools locate(const std::filesystem::path &root, HostTarget target);
std::vector<std::string> package_arguments(const std::string &project, const std::string &archive,
                                           HostTarget target);
int execute(const UnrealTools &tools, const ResolvedStep &step, HostTarget target,
            const std::filesystem::path &project, const std::filesystem::path &output);
} // namespace dh
