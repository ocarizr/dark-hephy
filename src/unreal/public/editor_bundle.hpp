#pragma once

#include <unreal/adapter.hpp>

namespace dh::unreal_detail
{
Result<bool> ugs_editor_payload_path(const std::filesystem::path &path,
                                     const std::filesystem::path &project_dir);
Result<build::Identity> ugs_editor_identity(const ResolvedBuild &editor, std::int64_t code_change);

Result<artifacts::VerifiedProduct> build_ugs_editor(
    const std::filesystem::path &source_root, const std::filesystem::path &project,
    const ResolvedBuild &editor, const ResolvedEditorBundle &bundle, const std::filesystem::path &output,
    const UnrealProcessContext &process, const std::function<dh::Result<void>()> &checkpoint,
    source_control::InspectBoundEditor inspect);
Result<void> publish_ugs_application_tools(const std::filesystem::path &root,
                                           const std::filesystem::path &work,
                                           const std::filesystem::path &output, const std::string &version,
                                           const UnrealProcessContext &process);
source_control::GitRevisionView pinned_revision();
} // namespace dh::unreal_detail
