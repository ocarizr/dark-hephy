#include "language.hpp"
#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace dh::syntax
{
class Reader
{
  public:
    explicit Reader(std::string_view text) : input(text)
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
                result.engine.provider = word();
                expect("{");
                expect("project");
                expect("=");
                result.engine.project = quoted();
                if (result.engine.project.empty())
                {
                    fail("expected a project path");
                }

                expect("}");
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
                    const auto step = word();
                    const auto operation = std::ranges::find(operations, step, &OperationSpec::spelling);
                    if (operation == std::end(operations) || !operation->allowed_in_pipeline)
                    {
                        fail("unsupported operation: " + step);
                    }

                    steps.push_back(operation->operation);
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
    size_t offset = 0;

    [[noreturn]] void fail(const std::string &message) const
    {
        throw std::invalid_argument("byte " + std::to_string(offset + 1) + ": " + message);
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
        expect("\"");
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
                fail("control character in path");
            }

            if (c == '\\')
            {
                if (offset == input.size() ||
                    (input[offset] != '\\' && input[offset] != '"' && input[offset] != '/'))
                {
                    fail("unsupported path escape");
                }

                c = input[offset++];
            }

            value += c;
        }

        fail("unterminated path");
    }
};
} // namespace dh::syntax

namespace dh
{
Definition parse(std::string_view text)
{
    if (text.starts_with("\xef\xbb\xbf"))
    {
        text.remove_prefix(3);
    }

    return syntax::Reader(text).read();
}
} // namespace dh
