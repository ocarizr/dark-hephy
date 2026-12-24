#pragma once
#include <artifacts/models/publication_options.hpp>
#include <build_specification/legacy/build.hpp>
#include <cstdint>
#include <optional>
#include <source_evidence/snapshot.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace dh
{
class EditorSourceStamp
{
  public:
    static EditorSourceStamp from_summary(std::int64_t stream_change, std::int64_t code_change)
    {
        return EditorSourceStamp(Summary{stream_change, code_change});
    }

    std::int64_t stream_change() const
    {
        return std::visit([](const auto &source) { return source.stream_change; }, observation);
    }

    std::int64_t code_change() const
    {
        return std::visit([](const auto &source) { return source.code_change; }, observation);
    }

    const EditorSourceEvidence *full_source() const &
    {
        return std::get_if<EditorSourceEvidence>(&observation);
    }

    const EditorSourceEvidence *full_source() const && = delete;
    bool operator==(const EditorSourceStamp &) const = default;

  private:
    struct Summary
    {
        std::int64_t stream_change;
        std::int64_t code_change;
        bool operator==(const Summary &) const = default;
    };

    explicit EditorSourceStamp(std::variant<Summary, EditorSourceEvidence> source)
        : observation(std::move(source))
    {
    }

    friend EditorSourceStamp editor_source_stamp(EditorSourceEvidence source);
    std::variant<Summary, EditorSourceEvidence> observation;
};

struct ResolvedEditorBundle
{
    std::string name;
    size_t build_step;
    std::optional<std::string> game_target{};
    std::optional<EditorSourceStamp> source{};

    const EditorSourceEvidence *full_source() const &
    {
        return source ? source->full_source() : nullptr;
    }

    const EditorSourceEvidence *full_source() const && = delete;
    bool operator==(const ResolvedEditorBundle &) const = default;
};

inline EditorSourceStamp editor_source_stamp(EditorSourceEvidence source)
{
    return EditorSourceStamp(std::move(source));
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
Result<std::string> zip_filename(std::string_view stem);
Result<std::string> identity_json(const build::Identity &identity);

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

Result<std::string_view> source_provider_name(SourceProvider provider);
Result<std::string_view> product_name(const ProductDescriptor &product);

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

Result<std::string> default_logical_name(const ProductDescriptor &product, const Origin &origin);
Result<void> validate_logical_name(std::string_view name);

struct PublicationRequest
{
    std::string store;
    ProductDescriptor product;
    build::Identity planned_build;
    std::optional<std::string> logical_name{};
    std::optional<ArchivePublication> archive{};
    bool operator==(const PublicationRequest &) const = default;
};

Result<std::string> project_stem(std::string_view project);
} // namespace dh::artifacts
