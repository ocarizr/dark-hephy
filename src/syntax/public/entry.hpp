#pragma once
#include <functional>
#include <models/operation.hpp>
#include <optional>
#include <result/result.hpp>
#include <syntax/ast.hpp>

namespace dh::syntax
{
enum class EntryKind
{
    Engine,
    Store,
    ContentPolicy,
    SecretStore,
    SecretInput,
    Environment,
    Pipeline,
    Variable,
    Parameter,
    Import,
    Step,
    Project,
    Scenes,
    Scene,
    Provider,
    Path,
    Transfer,
    Latest,
    Credential,
    Endpoint,
    Method,
    Authorization,
    Body,
    Headers,
    Property,
    Header,
    FileField,
    MetadataField,
    DigestHeader,
    SizeHeader,
    Encoding,
    Parent,
    Tool,
    Sdk,
    Version,
    Type,
    Default,
    Source,
    EditorContent,
    RestrictedContent,
    UnlistedMaps,
    RestrictedPaths,
    AllowedPaths,
    Role,
    Configuration,
    Platform,
    Target,
    Boot,
    Strict,
    Name,
    Archive,
    Policy,
    Container,
    To,
    Format,
    Channel,
    SecretAlias,
    Element,
};

struct EntryNode
{
    EntryKind kind;
    SourceLocation source;
    std::optional<Located<std::string>> name{};
    std::optional<Located<Initializer>> value{};
    std::optional<Operation> operation{};
    std::vector<EntryNode> children{};
    SourceLocation extent{};
};

struct Entry
{
    DefinitionEdition edition;
    std::vector<EntryNode> declarations;
};

enum class EntryStage
{
    Edition,
    Keyword,
    Open,
    Value,
    Close,
    End,
};

struct EntryEvent
{
    EntryStage stage;
    DefinitionEdition edition;
    const EntryNode *node;
    const EntryNode *parent;
    const EntryNode *root;
    SourceLocation cursor;
    bool file_diagnostic;
};

// The observer consumes parts of the owned tree in source order. It may reject a part before
// the parser reads the next token, preserving the ordering of contextual and syntax diagnostics.
// Event pointers borrow the current tree for the duration of the callback. Edition and End have no node.
using EntryObserver = std::function<Result<void>(const EntryEvent &)>;

Result<Entry> parse_entry(std::string_view text, std::string_view file = {},
                          const EntryObserver &observe = {});
} // namespace dh::syntax
