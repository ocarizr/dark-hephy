#pragma once

#include "darkhephy/unreal/unreal.hpp"

namespace dh::unreal_detail
{
bool ugs_editor_payload_path(const std::filesystem::path &path, const std::filesystem::path &project_dir);
build::Identity ugs_editor_identity(const ResolvedBuild &editor, std::int64_t code_change);

artifacts::VerifiedProduct build_ugs_editor(const std::filesystem::path &source_root,
                                            const std::filesystem::path &project, const ResolvedBuild &editor,
                                            const ResolvedEditorBundle &bundle,
                                            const std::filesystem::path &output,
                                            const UnrealProcessContext &process,
                                            const std::function<void()> &checkpoint,
                                            source_control::InspectBoundEditor inspect);
void publish_ugs_application_tools(const std::filesystem::path &root, const std::filesystem::path &work,
                                   const std::filesystem::path &output, const std::string &version,
                                   const UnrealProcessContext &process);
source_control::GitRevisionView pinned_revision();
} // namespace dh::unreal_detail
