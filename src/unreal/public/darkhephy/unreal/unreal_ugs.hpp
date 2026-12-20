#pragma once

#include "darkhephy/unreal/unreal.hpp"

namespace dh::unreal_detail
{
source_control::EditorSource inspect_ugs_source(const std::filesystem::path &project,
                                                const std::filesystem::path &root,
                                                source_control::InspectEditor inspect);

std::pair<artifacts::ZipExport, artifacts::ArchiveVersion> resume_ugs_application(
    const std::filesystem::path &root, artifacts::UgsChannel channel, const std::filesystem::path &output,
    const std::filesystem::path &receipt, std::string_view receipt_pin,
    const std::function<void()> &checkpoint, source_control::MaterializeUgsApplication materialize);

std::pair<artifacts::ZipExport, artifacts::ArchiveVersion> build_ugs_application(
    const std::filesystem::path &root, artifacts::UgsChannel channel, const std::filesystem::path &output,
    const UnrealProcessContext &process, const std::function<void()> &checkpoint,
    source_control::MaterializeUgsApplication materialize);
} // namespace dh::unreal_detail
