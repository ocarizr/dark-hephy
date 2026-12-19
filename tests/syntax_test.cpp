#include <CppUnitTest.h>
#include <darkhephy/syntax/grammar.hpp>
#include <stdexcept>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace dh::syntax
{
TEST_CLASS(SyntaxTest)
{
  public:
    TEST_METHOD(DecodesLegacyStrings)
    {
        Lexer cursor(R"(format 1 "literal\/\\" # comment)");
        Assert::IsTrue(cursor.read_edition() == DefinitionEdition::Format1);
        Assert::AreEqual(std::string("literal/\\"), cursor.quoted());
        Assert::IsTrue(cursor.remaining().empty());
    }

    TEST_METHOD(TracksUtf8AndCrLfByteSpans)
    {
        Lexer cursor("format 2\r\n# \xc3\xa9\r\n@unknown");
        Assert::IsTrue(cursor.read_edition() == DefinitionEdition::Format2);
        const auto reference = cursor.reference_value("a scene reference");
        Assert::AreEqual(std::string("unknown"), reference.value);
        Assert::IsTrue(reference.source == SourceLocation{17, 8, SourceToken::Reference});
        Assert::IsTrue(cursor.value_kind() == SourceToken::End);
    }

    TEST_METHOD(OwnsImportsAndUnresolvedModuleInitializers)
    {
        const auto module = parse_module(std::string(R"(
format 2
import "missing.dh" as lib
export let selected = @absent
let ref = $lib.absent
let label = "a\${literal}/${lib.absent}"
)"));
        Assert::AreEqual(size_t{4}, module.size());
        const auto &import = std::get<ImportDeclaration>(module[0]);
        Assert::AreEqual(std::string("missing.dh"), import.path.value);
        Assert::AreEqual(std::string("lib"), import.alias.value);

        const auto &exported = std::get<VariableDeclaration>(module[1]);
        Assert::IsTrue(exported.exported);
        Assert::IsTrue(exported.initializer.source.token == SourceToken::Reference);
        Assert::AreEqual(std::string("absent"),
                         std::get<Located<std::string>>(exported.initializer.value).value);

        const auto &reference = std::get<VariableDeclaration>(module[2]).initializer;
        Assert::AreEqual(std::string("lib"), std::get<VariableReference>(reference.value).alias);

        const auto &label = std::get<VariableDeclaration>(module[3]).initializer;
        const auto &value = std::get<StringTemplate>(label.value);
        Assert::AreEqual(std::string("a${literal}/"), value.literal);
        Assert::AreEqual(size_t{1}, value.interpolations.size());
        Assert::AreEqual(size_t{12}, value.interpolations.front().literal_offset);
        Assert::IsTrue(label.source.token == SourceToken::StringTemplate);
    }

    TEST_METHOD(ReadsEntryDeclarationsUsingTheirEdition)
    {
        Grammar first("format 1 let engine");
        first.read_edition();
        Assert::IsTrue(first.next_entry_declaration()->kind == EntryDeclaration::Unknown);
        Assert::IsTrue(first.next_entry_declaration()->kind == EntryDeclaration::Engine);

        Grammar second("format 2\r\n# test\r\nlet engine");
        second.read_edition();
        const auto head = second.next_entry_declaration();
        Assert::IsTrue(head->kind == EntryDeclaration::Variable);
        Assert::IsTrue(head->source == SourceLocation{19, 3, SourceToken::Identifier});
        Assert::IsTrue(second.next_entry_declaration()->kind == EntryDeclaration::Engine);
        Assert::IsFalse(second.next_entry_declaration().has_value());
    }

    TEST_METHOD(ReadsObjectFieldsAndReferenceArrayWithoutResolvingNames)
    {
        enum class Field
        {
            Scenes,
        };
        constexpr FieldSpec<Field> fields[]{{Field::Scenes, "scenes"}};
        Grammar grammar("format 2 {scenes=[@missing,@other]}");
        grammar.read_edition();
        grammar.expect("{");
        std::set<Field> seen;
        Assert::IsTrue(grammar.read_field(fields, seen) == Field::Scenes);
        grammar.expect_value_delimiter("[", "a scene list");
        const auto references =
            grammar.array_elements([&] { return grammar.reference_value("a scene reference"); });
        grammar.expect("}");
        Assert::AreEqual(size_t{2}, references.size());
        Assert::AreEqual(std::string("missing"), references[0].value);
        Assert::IsTrue(references[1].source.token == SourceToken::Reference);
        Assert::IsTrue(grammar.value_kind() == SourceToken::End);
    }

    TEST_METHOD(DistinguishesQuotedNamesAndRejectsIncompleteValues)
    {
        Grammar grammar(R"(format 2 "@same" @same)");
        grammar.read_edition();
        auto literal = grammar.read_initializer();
        auto reference = grammar.read_initializer();
        Assert::IsTrue(literal.source.token == SourceToken::String);
        Assert::AreEqual(std::string("@same"), std::get<std::string>(std::get<ScalarLiteral>(literal.value)));
        Assert::IsTrue(reference.source.token == SourceToken::Reference);
        Assert::ExpectException<std::invalid_argument>([] { parse_module("format 2 let missing ="); });
        Assert::ExpectException<std::invalid_argument>([] { parse_module("format 2 import \"mod.dh\" as"); });
        Assert::ExpectException<std::invalid_argument>([] { parse_module("format 2 let x = \"bad\\q\""); });
        Assert::ExpectException<std::invalid_argument>([] { parse_module("format 2 let x = 01"); });
    }

    TEST_METHOD(RejectsAJoinedEditionKeyword)
    {
        Lexer cursor("format2");
        Assert::ExpectException<std::invalid_argument>([&] { cursor.read_edition(); });
    }
};
} // namespace dh::syntax
