#pragma once

#include "target_metadata.hpp"
#include <unreal/editor_bundle.hpp>

namespace dh::unreal_detail
{
inline constexpr std::string_view artist_tools[]{
    "ShaderCompileWorker", "UnrealLightmass",   "InterchangeWorker",      "UnrealPak",
    "UnrealInsights",      "CrashReportClient", "CrashReportClientEditor"};

Result<void> check_ugs_editor_path(const std::filesystem::path &root, const std::filesystem::path &path);
Result<void> write_ugs_editor_text(const std::filesystem::path &path, std::string_view data);
Result<std::string_view> required_string(const unreal_target_metadata::Fields &fields, std::string_view key);
Result<std::string_view> field(const unreal_target_metadata::Fields &fields, std::string_view key);
Result<unreal_target_metadata::Fields> read_fields(const std::filesystem::path &path, std::string &storage);
Result<void> check_version(const unreal_target_metadata::Fields &version, std::int64_t code);
Result<std::filesystem::path> receipt_path(const std::filesystem::path &stage,
                                           const std::filesystem::path &project_dir, std::string_view target);
Result<std::filesystem::path> receipt_relative(std::string_view path,
                                               const std::filesystem::path &project_dir);
Result<void> require_binary(const std::filesystem::path &stage, const std::filesystem::path &relative);
Result<void> inspect_modules(const std::filesystem::path &file, std::string_view build_id,
                             std::set<std::string, std::less<>> &modules);
Result<void> require_declared_modules(const std::filesystem::path &descriptor,
                                      const std::set<std::string, std::less<>> &modules);
Result<void> verify_required_editor_payload(const std::filesystem::path &stage,
                                            const std::filesystem::path &project_dir);
Result<std::string> verify_ugs_version(const std::filesystem::path &stage,
                                       const std::filesystem::path &project, std::string_view editor,
                                       const EditorSourceEvidence &source);
Result<void> copy_runtime_file(const std::filesystem::path &root, const std::filesystem::path &work,
                               const std::filesystem::path &stage, const std::filesystem::path &relative,
                               const std::function<Result<void>()> &checkpoint);
Result<void> collect_content(const std::filesystem::path &root, const std::filesystem::path &work,
                             const std::filesystem::path &stage, const std::filesystem::path &directory,
                             const std::filesystem::path &project_dir,
                             const std::function<Result<void>()> &checkpoint);
Result<void> collect_runtime(const std::filesystem::path &root, const std::filesystem::path &work,
                             const std::filesystem::path &stage, const std::filesystem::path &project_dir,
                             std::string_view target, std::int64_t code,
                             const std::function<Result<void>()> &checkpoint);
Result<artifacts::VerifiedProduct> verify_editor_stage(
    const std::filesystem::path &root, const std::filesystem::path &work, const std::filesystem::path &stage,
    const std::filesystem::path &relative, const ResolvedBuild &editor, const ResolvedEditorBundle &bundle,
    const EditorSourceEvidence &source, const std::filesystem::path &dotnet,
    const std::function<dh::Result<void>()> &checkpoint);
} // namespace dh::unreal_detail
