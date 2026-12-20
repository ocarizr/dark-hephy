#include <CppUnitTest.h>
#include <darkhephy/syntax/entry.hpp>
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
        const auto tree = parse_entry("format 2 pipeline qa { package { scenes=[@missing,@other] } }");
        const auto &scenes = tree.declarations.at(0).children.at(0).children.at(0);
        Assert::IsTrue(scenes.kind == EntryKind::Scenes);
        Assert::AreEqual(size_t{2}, scenes.children.size());
        const auto &first = *scenes.children.at(0).value;
        Assert::AreEqual(std::string("missing"), std::get<Located<std::string>>(first.value).value);
        Assert::IsTrue(scenes.children.at(1).value->source.token == SourceToken::Reference);
        Assert::IsTrue(scenes.extent.token == SourceToken::Array);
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

    TEST_METHOD(ParsesCompleteFormatOneEntry)
    {
        const auto entry = parse_entry(R"(format 1
engine unknown { project = "Project.uproject" }
store qa { provider = "directory" path = "drop" }
pipeline delivery { package { configuration = "shipping" } publish { to = "qa" } })");
        Assert::IsTrue(entry.edition == DefinitionEdition::Format1);
        Assert::AreEqual(size_t{3}, entry.declarations.size());
        Assert::IsTrue(entry.declarations[2].kind == EntryKind::Pipeline);
        Assert::AreEqual(size_t{2}, entry.declarations[2].children.size());
    }

    TEST_METHOD(ParsesCompleteFormatTwoEntryWithoutBinding)
    {
        const auto entry = parse_entry(R"(format 2
import "absent.dh" as library
let selected = $library.scene
engine unknown { project = "Project.uproject" scenes = { harbor = "/Game/Harbor" } }
pipeline delivery { package { scenes = [@absent, $selected] boot = @absent } publish { to = @absent } })");
        Assert::IsTrue(entry.edition == DefinitionEdition::Format2);
        Assert::AreEqual(size_t{4}, entry.declarations.size());
        const auto &pipeline = entry.declarations[3];
        const auto &scenes = pipeline.children[0].children[0];
        Assert::IsTrue(scenes.kind == EntryKind::Scenes);
        Assert::AreEqual(size_t{2}, scenes.children.size());
        Assert::IsTrue(scenes.children[0].value->source.token == SourceToken::Reference);
        Assert::IsTrue(scenes.children[1].value->source.token == SourceToken::VariableReference);
    }

    TEST_METHOD(CompleteEntryTracksUtf8CrLfAndContainerSpans)
    {
        const std::string prefix = "\xef\xbb\xbf# \xc3\xa9\r\nformat 2\r\n";
        const std::string body = R"(engine unknown { project = "Project.uproject" })";
        const auto tree = parse_entry(prefix + body);
        const auto &engine = tree.declarations.at(0);
        Assert::IsTrue(engine.extent == SourceLocation{prefix.size() + 1, body.size(), SourceToken::Object});
        const auto &project = *engine.children.at(0).value;
        Assert::IsTrue(project.source ==
                       SourceLocation{prefix.size() + body.find('"') + 1, 18, SourceToken::String});
    }

    TEST_METHOD(ParsesExtendedEntryDeclarationsWithoutDomainLookups)
    {
        const auto tree = parse_entry(R"(
format 2
engine missing { project = $unknown }
parameter jobs { type = integer source = env("ABSENT") default = 1 }
environment studio { extends = @missing tool sdk { version = $unknown } }
content_policy qa { restricted_paths = ["/Game/Private"] editor_content = block }
secret_store vault { provider = unknown }
secret token { store = @unknown }
store remote { provider = http endpoint = "https://example.invalid"
               method = post body = { tag = $unknown } headers = { "X-Test" = "ok" } }
pipeline package_qa { environment = @studio consume_secret { input = @token } }
)");
        Assert::AreEqual(size_t{8}, tree.declarations.size());
        Assert::IsTrue(tree.declarations[1].children[1].kind == EntryKind::Source);
        Assert::IsTrue(tree.declarations[2].children[1].kind == EntryKind::Tool);
        Assert::IsTrue(tree.declarations[3].children[0].extent.token == SourceToken::Array);
        Assert::IsTrue(tree.declarations[6].children[3].children[0].kind == EntryKind::Property);
        Assert::IsTrue(tree.declarations[7].children[1].operation == Operation::ConsumeSecret);
    }

    TEST_METHOD(RejectsIncompleteOrMalformedEntryBodies)
    {
        Assert::ExpectException<std::invalid_argument>([] { parse_entry("format 1 engine unreal"); });
        Assert::ExpectException<std::invalid_argument>(
            [] { parse_entry("format 2 engine unreal { project = @missing }"); });
        Assert::ExpectException<std::invalid_argument>(
            [] { parse_entry("format 2 pipeline delivery { package { scenes = [@missing,] } }"); });
    }

    TEST_METHOD(RejectsAJoinedEditionKeyword)
    {
        Lexer cursor("format2");
        Assert::ExpectException<std::invalid_argument>([&] { cursor.read_edition(); });
    }
};
} // namespace dh::syntax
