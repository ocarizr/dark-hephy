#pragma once
#include "darkhephy/artifacts/artifact_options.hpp"
#include "darkhephy/build_specification/legacy/build.hpp"
#include <cstdint>
#include <darkhephy/source_evidence/source_proof.hpp>
#include <darkhephy/source_evidence/source_snapshot.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace dh
{
struct EditorSourceStamp
{
    std::int64_t stream_change;
    std::int64_t code_change;
    SourceProof proof{};
    bool operator==(const EditorSourceStamp &) const = default;
};

struct ResolvedEditorBundle
{
    std::string name;
    size_t build_step;
    std::optional<std::string> game_target{};
    std::optional<EditorSourceStamp> source{};
    bool operator==(const ResolvedEditorBundle &) const = default;
};

inline const EditorSourceEvidence &editor_source(const ResolvedEditorBundle &bundle)
{
    return bundle.source.value().proof.value<EditorSourceEvidence>();
}

inline EditorSourceStamp editor_source_stamp(const EditorSourceEvidence &source)
{
    return {source.stream_change, source.code_change, SourceProof::capture(source)};
}

} // namespace dh

namespace dh::artifacts
{
struct ContentQualification
{
    std::string report_sha256;
    size_t warnings;
    size_t explained_unexpected;
    bool operator==(const ContentQualification &) const = default;
};

std::string content_qualification_json(const ContentQualification &qualification);
inline constexpr std::string_view zip_export_directory = "exports";
std::string zip_filename(std::string_view stem);
std::string identity_json(const build::Identity &identity);

struct GamePackage
{
    build::BuildRole role;
    bool operator==(const GamePackage &) const = default;
};

struct EditorBundle
{
    bool operator==(const EditorBundle &) const = default;
};

struct ToolBundle
{
    bool operator==(const ToolBundle &) const = default;
};

using ProductDescriptor = std::variant<GamePackage, EditorBundle, ToolBundle>;

enum class SourceProvider
{
    Git,
    Perforce,
};

std::string_view source_provider_name(SourceProvider provider);
std::string_view product_name(const ProductDescriptor &product);

struct Origin
{
    std::optional<std::string> project{};
    std::optional<build::Identity> build{};
    std::optional<std::string> engine_revision{};
    std::optional<SourceProvider> source_provider{};
    std::optional<std::string> source_revision{};
    std::optional<std::int64_t> source_changelist{};
    std::optional<std::int64_t> source_code_changelist{};
    std::optional<std::int64_t> engine_import_changelist{};
    std::optional<std::string> engine_import_sha256{};
    std::optional<std::int64_t> engine_build_changelist{};
    std::optional<std::int64_t> stream_changelist{};
    std::optional<std::int64_t> editor_code_changelist{};
    std::optional<std::string> editor_stream_sha256{};
    std::optional<std::string> editor_inputs_sha256{};
};

std::string default_logical_name(const ProductDescriptor &product, const Origin &origin);
void validate_logical_name(std::string_view name);

struct PublicationRequest
{
    std::string store;
    ProductDescriptor product;
    build::Identity planned_build;
    std::optional<std::string> logical_name{};
    std::optional<ArchivePublication> archive{};
    bool operator==(const PublicationRequest &) const = default;
};

std::string project_stem(std::string_view project);
} // namespace dh::artifacts
