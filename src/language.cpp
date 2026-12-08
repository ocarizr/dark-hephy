#include "language.hpp"
#include <algorithm>
#include <cctype>
#include <set>
#include <stdexcept>
#include <utility>

namespace dh::syntax
{
enum class EngineField
{
    Project,
    Scenes,
};

enum class PackageField
{
    Scenes,
    Boot,
    Strict,
};

template <typename Field> struct FieldSpec
{
    Field field;
    std::string_view spelling;
};

constexpr FieldSpec<EngineField> engine_fields[]{{EngineField::Project, "project"},
                                                 {EngineField::Scenes, "scenes"}};
constexpr FieldSpec<PackageField> package_fields[]{
    {PackageField::Scenes, "scenes"}, {PackageField::Boot, "boot"}, {PackageField::Strict, "strict"}};

class Reader
{
  public:
    explicit Reader(std::string_view text) : input(text), offset(text.starts_with("\xef\xbb\xbf") ? 3 : 0)
    {
    }

    dh::Definition read()
    {
        dh::Definition result;
        expect("format");
        expect(dh::definition_format_version);
        while (!remaining().empty())
        {
            auto declaration = word();
            if (declaration == "engine" && result.engine.project.empty())
            {
                result.engine = engine();
            }
            else if (declaration == "pipeline")
            {
                auto name = word();
                if (std::ranges::find(builtin_workflows, name) != std::end(builtin_workflows) ||
                    name == reserved_lightbake_workflow || result.pipelines.contains(name))
                {
                    fail("duplicate or reserved workflow name");
                }

                expect("{");
                auto &steps = result.pipelines[name];
                while (!remaining().starts_with("}"))
                {
                    const auto start = location();
                    const auto spelling = word();
                    const auto operation = std::ranges::find(operations, spelling, &OperationSpec::spelling);
                    if (operation == std::end(operations) || !operation->allowed_in_pipeline)
                    {
                        fail("unsupported operation: " + spelling, start);
                    }

                    Step step{operation->operation};
                    if (step.operation == Operation::Package && remaining().starts_with("{"))
                    {
                        step.package = package();
                    }

                    steps.push_back(std::move(step));
                }

                if (steps.empty())
                {
                    fail("empty pipeline");
                }

                expect("}");
            }
            else
            {
                fail("unknown or duplicate declaration: " + declaration);
            }
        }

        if (result.engine.project.empty())
        {
            fail("missing engine declaration");
        }

        return result;
    }

  private:
    std::string_view input;
    size_t offset;

    SourceLocation location()
    {
        remaining();
        return {offset + 1};
    }

    [[noreturn]] void fail(const std::string &message, SourceLocation source) const
    {
        throw std::invalid_argument(at_source(source, message));
    }

    [[noreturn]] void fail(const std::string &message) const
    {
        fail(message, {offset + 1});
    }

    template <typename Field, size_t N>
    Field read_field(const FieldSpec<Field> (&catalog)[N], std::set<Field> &seen)
    {
        const auto start = location();
        const auto name = word();
        const auto match = std::ranges::find(catalog, name, &FieldSpec<Field>::spelling);
        if (match == std::end(catalog))
        {
            fail("unknown field: " + name, start);
        }

        if (!seen.insert(match->field).second)
        {
            fail("duplicate field: " + name, start);
        }

        expect("=");
        return match->field;
    }

    EngineResource engine()
    {
        EngineResource result{word(), {}};
        expect("{");
        std::set<EngineField> seen;
        while (!remaining().starts_with("}"))
        {
            switch (read_field(engine_fields, seen))
            {
            case EngineField::Project: {
                const auto start = location();
                result.project = quoted();
                if (result.project.empty())
                {
                    fail("expected a project path", start);
                }

                break;
            }
            case EngineField::Scenes:
                expect("{");
                while (!remaining().starts_with("}"))
                {
                    const auto start = location();
                    auto alias = word();
                    if (result.scenes.contains(alias))
                    {
                        fail("duplicate scene alias: " + alias, start);
                    }

                    expect("=");
                    result.scenes.emplace(std::move(alias), scene_string());
                }

                expect("}");
                break;
            }
        }

        if (!seen.contains(EngineField::Project))
        {
            fail("missing required field: project");
        }

        expect("}");
        return result;
    }

    PackageOptions package()
    {
        PackageOptions result;
        expect("{");
        std::set<PackageField> seen;
        while (!remaining().starts_with("}"))
        {
            const auto field_start = location();
            switch (read_field(package_fields, seen))
            {
            case PackageField::Scenes: {
                expect("[");
                std::vector<SceneReference> scenes;
                if (!remaining().starts_with("]"))
                {
                    scenes.push_back(scene_string());
                    while (remaining().starts_with(","))
                    {
                        expect(",");
                        scenes.push_back(scene_string());
                    }
                }

                expect("]");
                result.scenes = Located<std::vector<SceneReference>>{std::move(scenes), field_start};
                break;
            }
            case PackageField::Boot:
                result.boot = scene_string();
                break;
            case PackageField::Strict: {
                const auto start = location();
                const bool value = remaining().starts_with("true");
                if (!value && !remaining().starts_with("false"))
                {
                    fail("expected a boolean", start);
                }

                expect(value ? "true" : "false");
                result.strict = Located<bool>{value, start};
                break;
            }
            }
        }

        expect("}");
        return result;
    }

    Located<std::string> scene_string()
    {
        const auto start = location();
        return {quoted(), start};
    }

    std::string_view remaining()
    {
        while (offset < input.size())
        {
            if (input[offset] == '#')
            {
                while (offset < input.size() && input[offset] != '\n')
                {
                    ++offset;
                }
            }
            else if (std::isspace(static_cast<unsigned char>(input[offset])))
            {
                ++offset;
            }
            else
            {
                break;
            }
        }

        return input.substr(offset);
    }

    std::string word()
    {
        remaining();
        auto start = offset;
        while (offset < input.size() &&
               (std::islower(static_cast<unsigned char>(input[offset])) ||
                std::isdigit(static_cast<unsigned char>(input[offset])) || input[offset] == '_'))
        {
            ++offset;
        }

        if (offset == start || !std::islower(static_cast<unsigned char>(input[start])))
        {
            fail("expected identifier");
        }

        return std::string(input.substr(start, offset - start));
    }

    void expect(std::string_view token)
    {
        if (!remaining().starts_with(token))
        {
            fail("expected " + std::string(token));
        }

        offset += token.size();
        if (std::isalnum(static_cast<unsigned char>(token.back())) && offset < input.size() &&
            (std::isalnum(static_cast<unsigned char>(input[offset])) || input[offset] == '_'))
        {
            fail("missing token boundary");
        }
    }

    std::string quoted()
    {
        if (!remaining().starts_with('"'))
        {
            fail("expected a string");
        }

        ++offset;
        std::string value;
        while (offset < input.size())
        {
            char c = input[offset++];
            if (c == '"')
            {
                return value;
            }

            if (static_cast<unsigned char>(c) < 32)
            {
                fail("control character in string");
            }

            if (c == '\\')
            {
                if (offset == input.size() ||
                    (input[offset] != '\\' && input[offset] != '"' && input[offset] != '/'))
                {
                    fail("unsupported string escape");
                }

                c = input[offset++];
            }

            value += c;
        }

        fail("unterminated string");
    }
};
} // namespace dh::syntax

namespace dh
{
Definition parse(std::string_view text)
{
    return syntax::Reader(text).read();
}
} // namespace dh
