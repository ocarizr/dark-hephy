#pragma once

#include <CppUnitTest.h>
#include <result/result.hpp>
#include <string>
#include <string_view>
#include <utility>

namespace dh::testing
{
template <typename T> T expect_value(Result<T> result)
{
    if (const auto *error = result.error_if())
    {
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::Fail(
            std::wstring(error->message.begin(), error->message.end()).c_str());
    }

    auto *value = result.value_if();
    Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsNotNull(value);
    return std::move(*value);
}

inline void expect_value(Result<void> result)
{
    if (const auto *error = result.error_if())
    {
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::Fail(
            std::wstring(error->message.begin(), error->message.end()).c_str());
    }
}

template <typename T> void expect_failure(const Result<T> &result, std::string_view diagnostic = {})
{
    using Microsoft::VisualStudio::CppUnitTestFramework::Assert;
    const auto *error = result.error_if();
    Assert::IsNotNull(error);
    Assert::IsTrue(error->code == ErrorCode::InvalidInput);
    Assert::IsTrue(error->message.find(diagnostic) != std::string::npos);
}
} // namespace dh::testing
