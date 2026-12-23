# CPP-08 shared result contract

Include [`<result/result.hpp>`](../src/result/public/result.hpp) and declare an include edge to the
`result` target in the [shared inventory](../build/native-include-edges.props). The target is
header-only and has no Dark Hephy dependencies. The dedicated `result_test` project owns the
contract tests. [Phase F roadmap](milestone-7-engineering.md#phase-f--c-conventions-rtti-and-explicit-errors)

## Construct and observe

- `dh::Result<T>::success(args...)` constructs `T` in place.
  `dh::Result<void>::success()` records completion. `Result<T>::failure(dh::Error{code, message})`
  constructs a failure for either form. The alternative is explicit even for `Result<dh::Error>`.
  A discarded result triggers the compiler's `[[nodiscard]]` diagnostic.
- `has_value()` and contextual `bool` report the alternative. `value_if()` for non-void results
  and `error_if()` return pointers to the active subobject or `nullptr`. They are nonthrowing.
  Check the pointer or establish the active alternative before dereferencing. Access through
  const results is const.
- The inline storage owns exactly one alternative. `ErrorCode` supplies the stable category
  within the C++ contract, and `Error::message` supplies owned diagnostic text. Include the safe
  operation or context needed to act. Domain status, source spans, OS status and report or receipt
  fields remain domain data. Redact credentials, private responses and sensitive payloads at the
  producing boundary.
- Values support complete, unqualified, non-array object types with nonthrowing destruction.
  Result copy and move construction follow the available payload operations. The active
  alternative is fixed for the result's lifetime, so the API provides construction without
  assignment or in-place replacement. A failed construction produces no result. A completed move
  leaves the source's alternative unchanged with the payload's moved-from semantics. A moved-from
  error retains its code and its message has the standard moved-from string semantics.
- Accessors borrow from lvalues. Pointers refer to the original owner's subobject until that
  owner is destroyed and never follow a move into a different owner. A move or mutation can
  change the state of that subobject and invalidate references into it. Move a value or error from
  a named, mutable result to take ownership.
- Result storage requires no separate heap allocation. Payloads and the owned diagnostic string
  can allocate. Constructing the success alternative has the payload constructor's exception
  guarantee. Passing an error by value can copy or construct its message before `failure` starts.
  Moving that argument into failure storage and observing the result are nonthrowing. Copying a
  failed result can allocate. Exceptions remain enabled for payload operations and dependencies.

```cpp
#include <charconv>
#include <result/result.hpp>
#include <string_view>
#include <system_error>
#include <utility>

dh::Result<int> parse_count(std::string_view text)
{
    if (text.empty())
    {
        return dh::Result<int>::failure({dh::ErrorCode::InvalidInput, "Count is missing"});
    }

    int count{};
    const auto end = text.data() + text.size();
    const auto [next, status] = std::from_chars(text.data(), end, count);
    if (status != std::errc{} || next != end || count < 0)
    {
        return dh::Result<int>::failure(
            {dh::ErrorCode::InvalidInput, "Count must be a nonnegative integer"});
    }

    return dh::Result<int>::success(count);
}

dh::Result<void> validate_count(std::string_view text)
{
    auto parsed = parse_count(text);
    if (auto *error = parsed.error_if())
    {
        return dh::Result<void>::failure(std::move(*error));
    }

    return dh::Result<void>::success();
}
```

`dh::execution::Result` still represents an execution report, and `dh::provisioning::Error` still
carries provisioning-specific failure information on the CPP-08 base. Callers can use the three
names together. [Exception audit and migration handoff](cpp-08-exception-audit.md)

## Local verification

The focused v145 Release test build went red with C2653 and C2903 when the test project
first built against the empty contract header. The implementation passed all six MSTest cases.
The same six passed in x64 Debug and in the focused x64 Release AddressSanitizer build. The
full analyzed x64 Release solution passed with no warnings or errors using MSVC 19.52.37032.
MSTest reported 252 passed and 11 optional skips across 21 DLLs. The example above compiled
against the standalone include view.

A standalone compiler control consumed both result forms successfully. A companion compile
discarded `Result<int>::success(1)` and `Result<void>::failure(...)`. MSVC with
`/we4834 /GR- /EHsc` rejected both sites with C4834. Windows-targeting Clang 22.1.3 with
`-Werror -fno-rtti -fexceptions` likewise rejected both discarded results. Windows Release
parity with analysis reconciled 50 targets, 179 sources, 114 dependency edges, 20 static
archives and 74 standalone public headers. Linux and macOS MSBuild projections each contained
27 targets, 113 sources, 63 edges and 20 archives, with the header-only Result target present.
Native Linux and macOS build and runtime verification remains with their host jobs. The build
retains CPP-07's macOS exception ABI settings.

ENG-04 characterization passed all six cases on the retained 0.6.27 CPP-07 binary and on the
0.6.28 candidate. The Release CLI reported 0.6.28. Local logs are under ignored `out/cpp08/`
in the reusable checkout.

Python 3.14.3 and pytest 9.2.0 passed 726 tests with 75 skips in the non-release run and
all 70 release tests in a separate process. Running both groups in one Windows process hit
invalid inherited handles in the release fixtures. The separate runs cover the same selection.
A dedicated build check run passed 62 tests with one host-specific skip.

### Natvis

The shared [Natvis file](../build/DarkHephy.natvis) follows the QA-03 patterns for guarded state
summaries and restricted expansion. The MSVC v145 layout guard selects index 0 or 1. The
expected compact states are `Success (value)`, `Success (void)`, and failure with its code.
The named expansion shows the success flag and, for a failure, its code. A standalone
`dh::Error` exposes its code. The views hide the raw storage, diagnostic strings and payloads
from normal expansion, and use no calls into the debuggee.

The installed Visual Studio 18 Natvis schema accepted the file. Static tests verify the
privacy and guards and Windows parity checks evaluated registration. A disposable v145 Debug
fixture compiled with success, failure, void success, void failure and a standalone Error, and
included both domain-local types in the same translation unit. Visual Studio opened the
fixture on a locked desktop, which prevented observing compact summaries and expansions
in Locals. The states above are expected from the verified schema and MSVC layout.
[QA-03 Natvis evidence](milestone-7-qa03-quality.md#natvis-audit)
