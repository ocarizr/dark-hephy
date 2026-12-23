#pragma once
#include <set>
#include <span>
#include <syntax/entry.hpp>
#include <syntax/grammar.hpp>
#include <utility>

namespace dh::syntax
{
enum class EntryValue
{
    Identifier,
    LegacyIdentifier,
    Literal,
    StringField,
    Reference,
    ReferenceField,
    Boolean,
    BooleanField,
    EnumField,
    Initializer,
    ScalarField,
};

struct EntryField
{
    EntryKind kind;
    std::string_view spelling;
    EntryValue form;
    std::string_view expected{};
};

class EntryParser : public Grammar
{
  public:
    EntryParser(std::string_view text, std::string_view file, const EntryObserver &observe);
    Result<Entry> parse();

  private:
    const EntryObserver &observe;
    const EntryNode *root = nullptr;

    Result<void> notify(EntryStage stage, const EntryNode *node = nullptr, const EntryNode *parent = nullptr);
    EntryNode &append(EntryNode &parent, EntryKind kind, SourceLocation source);
    Result<void> declaration(EntryNode &node);
    Result<void> declaration_name(EntryNode &node, std::string_view expected = {});
    Result<void> variable(EntryNode &node, const EntryNode *parent);
    Result<void> parameter(EntryNode &node);
    Result<void> import(EntryNode &node);
    Result<void> engine(EntryNode &node);
    Result<void> store(EntryNode &node);
    Result<void> store_field(EntryNode &node, const EntryField &spec, SourceLocation start);
    Result<void> environment(EntryNode &node);
    Result<void> requirement(EntryNode &node, const EntryNode &parent);
    Result<void> content_policy(EntryNode &node);
    Result<void> pipeline(EntryNode &node);
    Result<void> pipeline_environment(EntryNode &node, SourceLocation start, bool &seen);
    Result<void> pipeline_step(EntryNode &node, std::string_view spelling, SourceLocation start);
    Result<void> step(EntryNode &node, const EntryNode &parent);
    Result<void> build_options(EntryNode &node);
    Result<void> publish(EntryNode &node);
    Result<void> bundle(EntryNode &node);
    Result<void> secret(EntryNode &node, std::string_view key, bool provider);
    Result<void> channel(EntryNode &node);
    Result<void> named_fields(EntryNode &node, EntryKind kind);
    Result<void> array(EntryNode &node, EntryValue form, std::string_view expected);
    Result<void> environment_source(EntryNode &field, const EntryNode &parent);

    Result<const EntryField *> field(std::span<const EntryField> catalog, std::set<EntryKind> &seen,
                                     bool assignment = true);
    Result<void> value(EntryNode &node, EntryValue form, std::string_view expected, const EntryNode &parent);
    Result<Located<Initializer>> parse_value(EntryValue form, std::string_view expected);
    Result<Located<Initializer>> legacy_identifier();
    Result<Located<Initializer>> boolean_field();
    Result<Located<Initializer>> string_field();
    Result<Located<Initializer>> reference(std::string_view expected);
    Result<Located<Initializer>> variable_read();
    bool has_variable(EntryValue form);
    Result<void> close(EntryNode &node, const EntryNode *parent = nullptr);
};
} // namespace dh::syntax
