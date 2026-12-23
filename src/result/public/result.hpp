#pragma once

#include <cstddef>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

namespace dh
{
enum class ErrorCode
{
    InvalidInput,
    InvalidState,
    NotFound,
    Unavailable,
    IoFailure,
    Cancelled,
    DependencyFailure
};

struct Error
{
    constexpr Error(ErrorCode error_code, std::string diagnostic) noexcept
        : code(error_code), message(std::move(diagnostic))
    {
    }

    ErrorCode code;
    std::string message;
};

// T is void or a complete, unqualified, non-array object with a nonthrowing destructor.
// The active alternative is fixed at construction. A move leaves the source in the same
// alternative with the moved-from subobject semantics of T or Error.
template <typename T>
    requires(std::is_same_v<T, void> ||
             (std::is_object_v<T> && !std::is_array_v<T> && std::is_same_v<T, std::remove_cv_t<T>> &&
              std::is_nothrow_destructible_v<T>))
class [[nodiscard]] Result
{
    using Value = std::conditional_t<std::is_void_v<T>, std::monostate, T>;
    using Storage = std::variant<Value, Error>;

  public:
    Result(const Result &) = default;
    Result(Result &&)
        requires std::is_move_constructible_v<Value>
    = default;
    Result(Result &&)
        requires(!std::is_move_constructible_v<Value>)
    = delete;
    Result &operator=(const Result &) = delete;
    Result &operator=(Result &&) = delete;

    template <typename... Args>
        requires std::is_constructible_v<T, Args...>
    static constexpr Result success(Args &&...args) noexcept(std::is_nothrow_constructible_v<T, Args...>)
    {
        return Result(std::in_place_index<value_index>, std::forward<Args>(args)...);
    }

    static constexpr Result success() noexcept
        requires std::is_void_v<T>
    {
        return Result(std::in_place_index<value_index>);
    }

    static constexpr Result failure(Error error) noexcept
    {
        return Result(std::in_place_index<error_index>, std::move(error));
    }

    constexpr bool has_value() const noexcept
    {
        return storage.index() == value_index;
    }

    constexpr explicit operator bool() const noexcept
    {
        return has_value();
    }

    // Borrow from an lvalue. Check for nullptr before dereferencing and keep the Result alive.
    constexpr T *value_if() & noexcept
        requires(!std::is_void_v<T>)
    {
        return std::get_if<value_index>(&storage);
    }

    constexpr const T *value_if() const & noexcept
        requires(!std::is_void_v<T>)
    {
        return std::get_if<value_index>(&storage);
    }

    const T *value_if() const && = delete;

    constexpr Error *error_if() & noexcept
    {
        return std::get_if<error_index>(&storage);
    }

    constexpr const Error *error_if() const & noexcept
    {
        return std::get_if<error_index>(&storage);
    }

    const Error *error_if() const && = delete;

  private:
    static constexpr std::size_t value_index = 0;
    static constexpr std::size_t error_index = 1;

    template <std::size_t Index, typename... Args>
    constexpr explicit Result(std::in_place_index_t<Index> alternative, Args &&...args) noexcept(
        std::is_nothrow_constructible_v<std::variant_alternative_t<Index, Storage>, Args...>)
        : storage(alternative, std::forward<Args>(args)...)
    {
    }

    // Construction can throw before a Result exists. No operation can replace the active member.
    Storage storage;
};
} // namespace dh
