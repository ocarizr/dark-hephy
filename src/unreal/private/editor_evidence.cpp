#include "adapter_internals.hpp"
#include <charconv>
#include <fstream>
#include <iterator>
#include <limits>
#include <models/json_fields.hpp>
#include <models/utf8.hpp>
#include <platform_contracts/files.hpp>
#include <set>
#include <stdexcept>

namespace fs = std::filesystem;

namespace dh::unreal_detail
{
namespace
{
using namespace std::string_view_literals;

constexpr auto utf8_bom = "\xef\xbb\xbf"sv;

Result<std::ifstream> open_evidence(const fs::path &path, const char *diagnostic)
{
    std::error_code error;
    if (fs::is_regular_file(path, error))
    {
        std::ifstream input(path, std::ios::binary);
        if (input)
        {
            return Result<std::ifstream>::success(std::move(input));
        }
    }

    return Result<std::ifstream>::failure({ErrorCode::IoFailure, diagnostic});
}

Result<unsigned> count_field(const json::Fields &fields, std::string_view name)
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
            return Result<unsigned>::success(value);
        }
    }

    return Result<unsigned>::failure(
        {ErrorCode::InvalidInput, "Invalid Automation report count: " + std::string(name)});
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

Result<void> verify_log(std::istream &log, size_t selected)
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
            return Result<void>::failure(
                {ErrorCode::InvalidState, "Automation log selection count disagrees with index.json"});
        }

        matched = true;
    }

    if (!matched || log.bad())
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "No readable Automation test selection in automation.log"});
    }

    return Result<void>::success();
}

Result<bool> passed_with_warnings(const json::Fields &test)
{
    auto errors = count_field(test, "errors");
    if (auto *error = errors.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    if (*errors.value_if() != 0)
    {
        return Result<bool>::failure({ErrorCode::InvalidState, "Automation report contains test errors"});
    }

    auto warnings = count_field(test, "warnings");
    if (auto *error = warnings.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    return Result<bool>::success(*warnings.value_if() > 0);
}

Result<size_t> verify_tests(const std::vector<json::Fields> &tests, const json::Fields &summary)
{
    size_t passed = 0;
    size_t warned = 0;
    std::set<std::string_view> paths;
    for (const auto &test : tests)
    {
        auto path = json::require_string_field(test, "fullTestPath", "Invalid Automation field: ");
        if (auto *error = path.error_if())
        {
            return Result<size_t>::failure(std::move(*error));
        }

        if (!paths.insert(*path.value_if()).second)
        {
            return Result<size_t>::failure(
                {ErrorCode::InvalidState, "Duplicate test path in Automation report"});
        }

        const auto state = json::string_field(test, "state");
        auto warnings = passed_with_warnings(test);
        if (auto *error = warnings.error_if())
        {
            return Result<size_t>::failure(std::move(*error));
        }

        if (state == "Skipped")
        {
            continue;
        }

        if (state != "Success")
        {
            return Result<size_t>::failure(
                {ErrorCode::InvalidState,
                 "Automation report contains a failed, incomplete or unknown test state"});
        }

        ++passed;
        warned += static_cast<size_t>(*warnings.value_if());
    }

    auto succeeded = count_field(summary, "succeeded");
    if (auto *error = succeeded.error_if())
    {
        return Result<size_t>::failure(std::move(*error));
    }

    constexpr auto totals = "Automation report totals disagree with the recorded test results";
    if (passed - warned != *succeeded.value_if())
    {
        return Result<size_t>::failure({ErrorCode::InvalidState, totals});
    }

    auto with_warnings = count_field(summary, "succeededWithWarnings");
    if (auto *error = with_warnings.error_if())
    {
        return Result<size_t>::failure(std::move(*error));
    }

    if (warned != *with_warnings.value_if())
    {
        return Result<size_t>::failure({ErrorCode::InvalidState, totals});
    }

    if (passed == 0)
    {
        return Result<size_t>::failure(
            {ErrorCode::InvalidState, "Automation report contains no executed tests"});
    }

    return Result<size_t>::success(passed);
}

Result<unsigned> report_count(std::string_view text, std::istream &log)
{
    if (text.starts_with(utf8_bom))
    {
        text.remove_prefix(utf8_bom.size());
    }

    if (invalid_utf8(text))
    {
        return Result<unsigned>::failure({ErrorCode::InvalidInput, "Automation index.json is not UTF-8"});
    }

    auto parsed = json::json_fields(text);
    if (auto *error = parsed.error_if())
    {
        return Result<unsigned>::failure(std::move(*error));
    }

    const auto &summary = *parsed.value_if();
    for (const auto name : {"failed", "notRun", "inProcess"})
    {
        auto count = count_field(summary, name);
        if (auto *error = count.error_if())
        {
            return Result<unsigned>::failure(std::move(*error));
        }

        if (*count.value_if() != 0)
        {
            return Result<unsigned>::failure(
                {ErrorCode::InvalidState, "Automation report includes failed or incomplete tests"});
        }
    }

    const auto entries = summary.find("tests");
    if (entries == summary.end())
    {
        return Result<unsigned>::failure(
            {ErrorCode::InvalidInput, "Automation report is missing its tests array"});
    }

    auto tests = json::json_objects(entries->second);
    if (auto *error = tests.error_if())
    {
        return Result<unsigned>::failure(std::move(*error));
    }

    auto passed = verify_tests(*tests.value_if(), summary);
    if (auto *error = passed.error_if())
    {
        return Result<unsigned>::failure(std::move(*error));
    }

    auto verified = verify_log(log, tests.value_if()->size());
    if (auto *error = verified.error_if())
    {
        return Result<unsigned>::failure(std::move(*error));
    }

    return Result<unsigned>::success(static_cast<unsigned>(*passed.value_if()));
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
    const auto invalid = [&](const Error &error) -> engine::CompletedOperation {
        return {exit_code, {}, "Invalid Unreal Smoke evidence: " + error.message};
    };
    std::error_code status;
    constexpr auto missing = "Missing or unreadable Automation index.json";
    if (!fs::is_regular_file(report, status))
    {
        return invalid({ErrorCode::IoFailure, missing});
    }

    auto text = platform::read_file(report, missing);
    if (auto *error = text.error_if())
    {
        return invalid(*error);
    }

    auto log_input = open_evidence(log, "Missing or unreadable automation.log");
    if (auto *error = log_input.error_if())
    {
        return invalid(*error);
    }

    auto count = report_count(*text.value_if(), *log_input.value_if());
    if (auto *error = count.error_if())
    {
        return invalid(*error);
    }

    return {exit_code, engine::SmokeEvidence{report, log, *count.value_if(), engine::SmokeOutcome::Passed}};
}
} // namespace dh::unreal_detail
