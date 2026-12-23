#include "adapter_internals.hpp"
#include <charconv>
#include <fstream>
#include <iterator>
#include <limits>
#include <models/json_fields.hpp>
#include <models/utf8.hpp>
#include <result/throwing_boundary.hpp>
#include <set>
#include <stdexcept>

namespace fs = std::filesystem;

namespace dh::unreal_detail
{
namespace
{
using namespace std::string_view_literals;

constexpr auto utf8_bom = "\xef\xbb\xbf"sv;

std::ifstream open_evidence(const fs::path &path, const char *diagnostic)
{
    std::error_code error;
    if (fs::is_regular_file(path, error))
    {
        std::ifstream input(path, std::ios::binary);
        if (input)
        {
            return input;
        }
    }

    throw std::runtime_error(diagnostic);
}

unsigned count_field(const json::Fields &fields, std::string_view name)
{
    const auto field = fields.find(name);
    if (field != fields.end())
    {
        unsigned value{};
        const auto text = field->second;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (error == std::errc{} && end == text.data() + text.size() &&
            value <= static_cast<unsigned>(std::numeric_limits<std::int32_t>::max()))
        {
            return value;
        }
    }

    throw std::runtime_error("Invalid Automation report count: " + std::string(name));
}

std::string_view log_message(std::string_view line)
{
    if (line.starts_with(utf8_bom))
    {
        line.remove_prefix(utf8_bom.size());
    }

    if (line.ends_with('\r'))
    {
        line.remove_suffix(1);
    }

    // Engine file logging can prefix the category with [timestamp][frame].
    for (int field = 0; field < 2 && line.starts_with('['); ++field)
    {
        const auto end = line.find(']');
        if (end == line.npos)
        {
            return {};
        }

        line.remove_prefix(end + 1);
    }

    return line;
}

void verify_log(std::istream &log, size_t selected)
{
    constexpr auto prefix = "LogAutomationCommandLine: Display: Running "sv;
    constexpr auto suffix = " Automation Tests"sv;
    bool matched = false;
    std::string line;
    while (std::getline(log, line))
    {
        const auto message = log_message(line);
        if (!message.starts_with(prefix))
        {
            continue;
        }

        const auto text = message.substr(prefix.size());
        size_t count{};
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), count);
        if (error != std::errc{} || std::string_view(end, text.data() + text.size()) != suffix ||
            count != selected)
        {
            throw std::runtime_error("Automation log selection count disagrees with index.json");
        }

        matched = true;
    }

    if (!matched || log.bad())
    {
        throw std::runtime_error("No readable Automation test selection in automation.log");
    }
}

bool passed_with_warnings(const json::Fields &test)
{
    if (count_field(test, "errors") != 0)
    {
        throw std::runtime_error("Automation report contains test errors");
    }

    return count_field(test, "warnings") > 0;
}

size_t verify_tests(const std::vector<json::Fields> &tests, const json::Fields &summary)
{
    size_t passed = 0;
    size_t warned = 0;
    std::set<std::string_view> paths;
    for (const auto &test : tests)
    {
        const auto path = dh::legacy::metadata_or_throw(
            json::require_string_field(test, "fullTestPath", "Invalid Automation field: "));
        if (!paths.insert(path).second)
        {
            throw std::runtime_error("Duplicate test path in Automation report");
        }

        const auto state = json::string_field(test, "state");
        const auto warnings = passed_with_warnings(test);
        if (state == "Skipped")
        {
            continue;
        }

        if (state != "Success")
        {
            throw std::runtime_error("Automation report contains a failed, incomplete or unknown test state");
        }

        ++passed;
        warned += static_cast<size_t>(warnings);
    }

    if (passed - warned != count_field(summary, "succeeded") ||
        warned != count_field(summary, "succeededWithWarnings"))
    {
        throw std::runtime_error("Automation report totals disagree with the recorded test results");
    }

    if (passed == 0)
    {
        throw std::runtime_error("Automation report contains no executed tests");
    }

    return passed;
}

unsigned report_count(std::string_view text, std::istream &log)
{
    if (text.starts_with(utf8_bom))
    {
        text.remove_prefix(utf8_bom.size());
    }

    if (invalid_utf8(text))
    {
        throw std::runtime_error("Automation index.json is not UTF-8");
    }

    const auto summary = dh::legacy::metadata_or_throw(json::json_fields(text));
    if (count_field(summary, "failed") != 0 || count_field(summary, "notRun") != 0 ||
        count_field(summary, "inProcess") != 0)
    {
        throw std::runtime_error("Automation report includes failed or incomplete tests");
    }

    const auto entries = summary.find("tests");
    if (entries == summary.end())
    {
        throw std::runtime_error("Automation report is missing its tests array");
    }

    const auto tests = dh::legacy::metadata_or_throw(json::json_objects(entries->second));
    const auto passed = verify_tests(tests, summary);
    verify_log(log, tests.size());
    return static_cast<unsigned>(passed);
}
} // namespace

engine::CompletedOperation read_smoke_evidence(int exit_code, const fs::path &output)
{
    if (exit_code != 0)
    {
        return {exit_code};
    }

    const auto report = output / "index.json";
    const auto log = output / "automation.log";
    try
    {
        auto input = open_evidence(report, "Missing or unreadable Automation index.json");
        const std::string text(std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{});
        auto log_input = open_evidence(log, "Missing or unreadable automation.log");
        const auto count = report_count(text, log_input);
        return {exit_code, engine::SmokeEvidence{report, log, count, engine::SmokeOutcome::Passed}};
    }
    catch (const std::runtime_error &failure)
    {
        return {exit_code, {}, "Invalid Unreal Smoke evidence: " + std::string(failure.what())};
    }
}
} // namespace dh::unreal_detail
