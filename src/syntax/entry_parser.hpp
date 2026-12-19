#pragma once
#include <darkhephy/syntax/entry.hpp>
#include <darkhephy/syntax/grammar.hpp>
#include <set>
#include <span>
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
    Entry parse();

  private:
    const EntryObserver &observe;
    const EntryNode *root = nullptr;

    void notify(EntryStage stage, const EntryNode *node = nullptr, const EntryNode *parent = nullptr);
    EntryNode &append(EntryNode &parent, EntryKind kind, SourceLocation source);
    void declaration(EntryNode &node);
    void declaration_name(EntryNode &node, std::string_view expected = {});
    void variable(EntryNode &node, const EntryNode *parent);
    void parameter(EntryNode &node);
    void import(EntryNode &node);
    void engine(EntryNode &node);
    void store(EntryNode &node);
    void environment(EntryNode &node);
    void requirement(EntryNode &node, const EntryNode &parent);
    void content_policy(EntryNode &node);
    void pipeline(EntryNode &node);
    void step(EntryNode &node, const EntryNode &parent);
    void build_options(EntryNode &node);
    void publish(EntryNode &node);
    void bundle(EntryNode &node);
    void secret(EntryNode &node, std::string_view key, bool provider);
    void channel(EntryNode &node);
    void named_fields(EntryNode &node, EntryKind kind);
    void array(EntryNode &node, EntryValue form, std::string_view expected);
    void environment_source(EntryNode &field, const EntryNode &parent);

    const EntryField &field(std::span<const EntryField> catalog, std::set<EntryKind> &seen,
                            bool assignment = true);
    void value(EntryNode &node, EntryValue form, std::string_view expected, const EntryNode &parent);
    Located<Initializer> parse_value(EntryValue form, std::string_view expected);
    Located<Initializer> string_field();
    Located<Initializer> reference(std::string_view expected);
    Located<Initializer> variable_read();
    bool has_variable(EntryValue form);
    void close(EntryNode &node, const EntryNode *parent = nullptr);
};
} // namespace dh::syntax
