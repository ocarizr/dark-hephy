#pragma once

#include <unreal/editor_bundle.hpp>

namespace dh::unreal_detail
{
inline constexpr std::string_view artist_tools[]{
    "ShaderCompileWorker", "UnrealLightmass",   "InterchangeWorker",      "UnrealPak",
    "UnrealInsights",      "CrashReportClient", "CrashReportClientEditor"};

void check_ugs_editor_path(const std::filesystem::path &root, const std::filesystem::path &path);
void write_ugs_editor_text(const std::filesystem::path &path, std::string_view data);
artifacts::VerifiedProduct verify_editor_stage(
    const std::filesystem::path &root, const std::filesystem::path &work, const std::filesystem::path &stage,
    const std::filesystem::path &relative, const ResolvedBuild &editor, const ResolvedEditorBundle &bundle,
    const EditorSourceEvidence &source, const std::filesystem::path &dotnet,
    const std::function<void()> &checkpoint);
} // namespace dh::unreal_detail
