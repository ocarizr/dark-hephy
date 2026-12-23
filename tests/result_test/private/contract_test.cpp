#include <CppUnitTest.h>
#include <memory>
#include <result/result.hpp>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace dh
{
namespace
{
struct Payload
{
    explicit constexpr Payload(int input) noexcept : number(input)
    {
    }

    int number;
};

struct CopyOnly
{
    CopyOnly() = default;
    CopyOnly(const CopyOnly &) = default;
    CopyOnly(CopyOnly &&) = delete;
};

struct Immovable
{
    explicit constexpr Immovable(int input) noexcept : number(input)
    {
    }

    Immovable(const Immovable &) = delete;
    Immovable(Immovable &&) = delete;

    int number;
};

struct ThrowingDestructor
{
    ~ThrowingDestructor() noexcept(false);
};

template <typename T>
concept HasResult = requires { typename Result<T>; };

struct Lifetime
{
    explicit Lifetime(int &live) noexcept : count(live)
    {
        ++count;
    }

    Lifetime(const Lifetime &other) noexcept : Lifetime(other.count)
    {
    }

    Lifetime(Lifetime &&other) noexcept : Lifetime(other.count)
    {
    }

    ~Lifetime()
    {
        --count;
    }

    int &count;
};

struct Throwing
{
    explicit Throwing(bool fail)
    {
        if (fail)
        {
            throw std::runtime_error("construct");
        }
    }

    Throwing(const Throwing &)
    {
        throw std::runtime_error("copy");
    }

    Throwing(Throwing &&)
    {
        throw std::runtime_error("move");
    }
};

template <typename T>
concept HasRvalueError = requires(T &&value) { std::move(value).error_if(); };

template <typename T>
concept HasRvalueValue = requires(T &&value) { std::move(value).value_if(); };

template <typename T>
concept HasValue = requires(T &value) { value.value_if(); };

constexpr bool constexpr_success()
{
    const auto value = Result<Payload>::success(17);
    const auto immovable = Result<Immovable>::success(31);
    const auto no_value = Result<void>::success();
    return value && value.value_if()->number == 17 && !value.error_if() && no_value && !no_value.error_if() &&
           immovable.value_if()->number == 31;
}

static_assert(!HasResult<int &> && !HasResult<const int> && !HasResult<int[2]>);
static_assert(!HasResult<ThrowingDestructor>);
static_assert(!std::is_copy_constructible_v<Result<Immovable>>);
static_assert(!std::is_move_constructible_v<Result<Immovable>>);
static_assert(!noexcept(Result<int>::failure(std::declval<const Error &>())));
static_assert(constexpr_success());
static_assert(!std::is_default_constructible_v<Result<int>>);
static_assert(!std::is_default_constructible_v<Result<void>>);
static_assert(!std::is_convertible_v<int, Result<int>>);
static_assert(!std::is_convertible_v<Error, Result<Error>>);
static_assert(!std::is_convertible_v<Result<int>, bool>);
static_assert(std::is_copy_constructible_v<Result<Payload>>);
static_assert(std::is_copy_constructible_v<Result<CopyOnly>>);
static_assert(!std::is_move_constructible_v<Result<CopyOnly>>);
static_assert(std::is_nothrow_move_constructible_v<Result<std::unique_ptr<int>>>);
static_assert(!std::is_copy_constructible_v<Result<std::unique_ptr<int>>>);
static_assert(!std::is_copy_assignable_v<Result<Payload>>);
static_assert(!std::is_move_assignable_v<Result<void>>);
static_assert(!HasRvalueError<Result<int>> && !HasRvalueError<const Result<int>>);
static_assert(!HasRvalueValue<Result<int>> && !HasRvalueValue<const Result<int>>);
static_assert(!HasValue<Result<void>>);
static_assert(std::is_same_v<decltype(std::declval<const Result<int> &>().value_if()), const int *>);
static_assert(noexcept(Result<Payload>::success(17)));
static_assert(noexcept(Result<void>::success()));
static_assert(noexcept(Result<Throwing>::failure(std::declval<Error &&>())));
static_assert(!noexcept(Result<Throwing>::success(false)));
static_assert(!std::is_nothrow_copy_constructible_v<Result<Throwing>>);
static_assert(!std::is_nothrow_move_constructible_v<Result<Throwing>>);
static_assert(noexcept(std::declval<Result<int> &>().value_if()));
static_assert(noexcept(std::declval<const Result<void> &>().error_if()));
} // namespace

TEST_CLASS(ResultContractTest)
{
  public:
    TEST_METHOD(ObservesSuccessAndFailureWithoutThrowing)
    {
        auto value = Result<Payload>::success(41);
        Assert::IsTrue(value.has_value());
        Assert::IsTrue(static_cast<bool>(value));
        Assert::IsTrue(value.error_if() == nullptr);
        value.value_if()->number = 42;
        Assert::AreEqual(42, value.value_if()->number);

        std::string message = "settings file missing";
        const auto failure = Result<Payload>::failure(Error{ErrorCode::NotFound, message});
        message.clear();
        Assert::IsFalse(failure.has_value());
        Assert::IsTrue(failure.value_if() == nullptr);
        const auto *error = failure.error_if();
        Assert::IsNotNull(error);
        Assert::IsTrue(error->code == ErrorCode::NotFound);
        Assert::IsTrue(error->message == "settings file missing");
    }

    TEST_METHOD(ObservesBothVoidStates)
    {
        const auto done = Result<void>::success();
        auto failed = Result<void>::failure(Error{ErrorCode::Cancelled, "cancelled"});
        Assert::IsTrue(done.has_value());
        Assert::IsTrue(done.error_if() == nullptr);
        Assert::IsFalse(static_cast<bool>(failed));
        Assert::IsTrue(failed.error_if()->code == ErrorCode::Cancelled);

        const Result<void> copied(failed);
        const Result<void> moved(std::move(failed));
        Assert::IsTrue(copied.error_if()->message == "cancelled");
        Assert::IsTrue(moved.error_if()->message == "cancelled");
        Assert::IsFalse(failed.has_value());
    }

    TEST_METHOD(ErrorPayloadAndFailureAreDifferentAlternatives)
    {
        const auto value = Result<Error>::success(Error{ErrorCode::InvalidInput, "reported"});
        const auto failure = Result<Error>::failure(Error{ErrorCode::InvalidInput, "rejected"});
        Assert::IsTrue(value.value_if()->message == "reported");
        Assert::IsTrue(value.error_if() == nullptr);
        Assert::IsTrue(failure.value_if() == nullptr);
        Assert::IsTrue(failure.error_if()->message == "rejected");
    }

    TEST_METHOD(MovesUniqueOwnershipAndKeepsSourceAlternative)
    {
        auto source = Result<std::unique_ptr<int>>::success(std::make_unique<int>(76));
        auto moved = std::move(source);
        Assert::IsTrue(source.has_value());
        Assert::IsTrue(*source.value_if() == nullptr);
        Assert::AreEqual(76, **moved.value_if());

        auto extracted = std::move(*moved.value_if());
        Assert::IsTrue(moved.has_value());
        Assert::AreEqual(76, *extracted);
    }

    TEST_METHOD(DestroysOnlyConstructedPayloadsAndOwnsEveryCopy)
    {
        int live = 0;
        {
            const auto failed = Result<Lifetime>::failure(Error{ErrorCode::Unavailable, {}});
            Assert::IsFalse(failed.has_value());
            Assert::AreEqual(0, live);
            auto value = Result<Lifetime>::success(live);
            Assert::AreEqual(1, live);
            const auto copy = value;
            const auto moved = std::move(value);
            Assert::AreEqual(3, live);
            Assert::IsTrue(copy.value_if() != moved.value_if());
        }

        Assert::AreEqual(0, live);
    }

    TEST_METHOD(PayloadExceptionsLeaveNoPartlyConstructedResult)
    {
        Assert::ExpectException<std::runtime_error>(
            [] { static_cast<void>(Result<Throwing>::success(true)); });
        auto value = Result<Throwing>::success(false);
        auto *payload = value.value_if();
        Assert::ExpectException<std::runtime_error>([&] { static_cast<void>(Result<Throwing>(value)); });
        Assert::ExpectException<std::runtime_error>(
            [&] { static_cast<void>(Result<Throwing>(std::move(value))); });
        Assert::IsTrue(value.has_value());
        Assert::IsTrue(value.value_if() == payload);
        Assert::IsTrue(value.error_if() == nullptr);

        const auto failure = Result<Throwing>::failure(Error{ErrorCode::IoFailure, "read failed"});
        const auto copied = failure;
        Assert::IsTrue(copied.error_if()->code == ErrorCode::IoFailure);
    }
};
} // namespace dh
