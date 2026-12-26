# CPP-13 explicit error enforcement

CPP-13 opens Phase F.4 from [CPP-12 at `0bf8e21`](cpp-12-command-execution-results.md).
The executable and native contracts changed, so the candidate uses patch version 0.6.33.
DIST-02 owns 0.7.0.

## Required checks

The [engineering gate](engineering-quality.md) checks production C and C++ sources and
headers in the candidate tree, including new unignored working-tree files and code in both
represented preprocessor branches. Findings have source locations and block **quality** in
pull request and main health. Approved syntax is separate from the ENG-02 debt and temporary
exceptions registers. Every review entry must match one site.

| Check | Automated coverage |
| --- | --- |
| Internal exceptions | Reconcile the pinned C++ syntax tree and the CPP-08 lexer for explicit exception keywords. Reject throw, rethrow, exception transport through the named standard bridges, and the retired result-to-exception include. Reject unmatched syntax and raw exception keywords hidden in macro bodies. |
| Dependency translations | Require one specifically typed handler, a direct typed failure return, and an exact path, callable and token match for the reviewed region. The signature, protected code, and handler types, operands and diagnostics are subject to review. Whitespace and comments can move without granting more scope. |
| Exception guarantees | Accept trivial scalar literal or empty void definitions and matching single-return `decltype(auto)` wrappers using `noexcept(noexcept(expression))`. An explicit `noexcept(false)` permits propagation. Other explicit declarations and definitions require a reviewed token match. The compiler probes check both throwing and nonthrowing payload construction. |
| Results | The native compiler treats a discarded `[[nodiscard]]` result as an error under the production warning flags. Parity compiles a positive checked-use control and requires separate diagnostics for discarded value and void results. The source check rejects common explicit discards, unused observers and direct dereferences of a named result's value or error without a visible guard for that alternative. It recognizes guarded branches, early exits, short-circuit expressions and the existing check-every-result loop. |
| Owned I/O | Check common named filesystem operations for the `error_code` overload, preserving queries on already obtained `file_status` values. Check explicit directory iterator constructors and increments, stream exception mode setters, unchecked standalone C file I/O calls and close/status handling on directly declared local output streams. |

C++20's header-only [shared result](cpp-08-result-contract.md) remains the contract for
expected failures. Compiler exceptions remain enabled. [CPP-07's compiler gates](cpp-07-production-rtti.md)
continue to require RTTI off for Windows and Linux and a separate RTTI-free macOS syntax check.
The linked macOS process retains the CPP-07 system-library exception ABI setting. The
production exception policy leaves MSTest, fixture sources and parity compiler controls
available for deliberate dependency and language tests.

## Reviewed dependency handlers

The syntax and lexer inventory found eight production try/catch pairs, 23 explicit
`noexcept` sites and zero production throw or rethrow expressions. The path encoders have no `error_code` overload. Their catches
cover encoding plus local construction or packaging of the return value, which can separately
fail to allocate. Git and Unreal isolate their dependency operation before formatting or
calling the next checked function.

| Owner and function | Dependency operation and translated result |
| --- | --- |
| CLI, `argument_path` | Construct a native path from the option's UTF-8 code units. Translate `std::filesystem::filesystem_error` to `IoFailure` with the existing path diagnostic. |
| CLI, `display_path` | Convert to generic or native UTF-8 using `generic_u8string()` or `u8string()`. Translate the encoding exception to the existing CLI `IoFailure`. |
| CLI, `native_display_path` | Call native narrow `path::string()` for the existing presentation contract. Translate the encoding exception to the existing CLI `IoFailure`. |
| Platform Contracts, `path_from_utf8` | After UTF-8 validation, construct the native path from a UTF-8 string. Translate the filesystem encoding exception to `IoFailure` using the operation and error code message. |
| Platform Contracts, `path_to_utf8` | Call `path::u8string()` and return owned UTF-8 bytes. Translate the filesystem encoding exception to `IoFailure` with the operation and error code message. |
| Platform Contracts, `generic_path_to_utf8` | Call `path::generic_u8string()` for publication paths. Translate the filesystem encoding exception to `IoFailure` with the operation and error code message. |
| Git, `scratch_name` | Construct `std::random_device` and draw twice. The dependency can signal acquisition or generation failure through `std::runtime_error`. Return `Unavailable` with the fixed scratch-name diagnostic. Formatting happens after the catch. |
| Unreal, `manifest_text` | Convert bounded, BOM-marked UTF-16 metadata into a native path through `std::filesystem::path`. Translate its filesystem encoding exception to `IoFailure` with the manifest encoding diagnostic and error code. The subsequent path-to-UTF-8 conversion has its own checked result. |

## Reviewed exception guarantees

| Owner | Guarantee |
| --- | --- |
| Models and Platform Services, host target query | Its declaration and host implementations return a compile-time enum constant for each of Windows, Linux and macOS. |
| Platform Contracts and Services, cancellation query | The Windows implementation uses a nonthrowing relaxed atomic load. The POSIX implementation reads and compares a signal flag. |
| Platform Contracts and Services, credential clearing | The span accessors, native Windows memory clear and POSIX volatile stores are nonthrowing. |
| Platform Contracts and Services, Windows handle release/discard | `CloseHandleOnExit` and `discard_open_file` use native handle APIs that return status. Discard is best-effort rollback of a failed operation; explicit I/O and commit paths own the primary outcome. |
| Provisioning, staging handle move | The constructor exchanges a native handle and an invalid sentinel. |
| Result, owned error and success/failure construction | The Error constructor moves an already supplied default-allocator string. The success and private storage constructors are conditional on construction of the selected alternative, including the forwarded argument categories. Void success constructs `monostate`. Failure moves the supplied error into storage. Construction of the arguments may fail before any of these functions is entered. |
| Result, state and accessors | Variant index and `get_if` inspection are nonthrowing. The Boolean conversion delegates to `has_value()`. |

## Production corrections and review limits

- Executable inspection now returns a checked Boolean. On POSIX the filesystem status call
  uses `error_code`. Missing paths and non-executables remain successful false observations.
  Windows still recognizes the established native binary types and reports an actual
  inspection failure from Win32 status. Git retains the revision and unknown cleanliness
  when inspection fails. The Windows PE reader preserves optional absence for missing or
  incompatible files and reports opening or reading failures separately. Environment
  readiness propagates those failures. Provisioning forwards them or projects them into
  its existing preview status. The Windows platform test covers absence, a non-executable
  file and sharing denial for both probes. [GetBinaryTypeW status contract](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-getbinarytypew#return-value)
- Managed recovery now constructs and forwards its typed error without dereferencing an
  error pointer from an assumed failed result. The evidence and exit mapping are preserved.
  The Unreal process report makes its value access conditional on the successful launch
  result and retains the same native exit and launch-failure mapping.
- Review the normal return type for each new internal effect, including callback signatures.
  Require typed propagation when an operation can fail as expected. Keep deliberate
  optional absence, domain status, cancellation, native exits and report data distinct.
  Review first-failure retention, partial writes, retry, cleanup and redaction along the
  owning call chain.
- Tree-sitter supplies source structure. C++ overload resolution, implicit destruction,
  macro expansion, downstream dependency behavior, and arbitrary template instantiations
  remain compiler and reviewer responsibilities. Review a new `noexcept` claim with its
  argument, conversion, call, return and cleanup guarantees on every relevant host.
  Keep dependency catches as narrow as the actual recoverable operation. Update the
  exact review entry and its justification together when that operation changes.
- Result checks cover common direct guard forms. Review indirect borrows and lifetime,
  captured or shadowed objects, aliases and member paths, discarded values hidden behind
  indirection, cross-function propagation and control flow outside the represented forms.
  Review membership and error-code consumption at filesystem calls. Native API statuses,
  read/write sizes, stream state resets, partial outcomes and destructor-only rollback
  require review wherever the source pattern does not establish the behavior. The gates
  do not prove that ordinary library code cannot throw or that every failure is handled.

## Reproduce and verify

From the repository root, install `python/testing/requirements.txt` with
`python -m pip install --upgrade -r python/testing/requirements.txt`. Run the syntax checks
on the working tree or add `--revision HEAD` to run them on the committed candidate.

```powershell
python -m pytest --version
python -m pytest python/tests/engineering_checks python/tests/build_checks
python -m python.engineering.check_engineering --base origin/main --release
python -m python.formatting.check_format
python -m python.engineering.exception_sites 31888fa --output out/cpp08-exception-sites.md
git diff --no-index docs/cpp-08-exception-sites.md out/cpp08-exception-sites.md
```

Run the Windows x64 Release build from a VS 2026 Developer PowerShell. Run pytest against
the built CLI and run the offline release checks in a separate process.

```powershell
msbuild DarkHephy.sln /m /p:Configuration=Release /p:Platform=x64 /p:RunCodeAnalysis=true
python python/build/native_parity.py --msvc-analysis --report out/cpp13/windows-parity.json
$suites = (Get-ChildItem out/windows-x64/Release/*_test.dll).FullName
python python/tests/build_checks/run_native_tests.py --runner (Get-Command vstest.console.exe).Source --report out/cpp13/native.trx @suites
$env:DARKHEPHY_BINARY = "out/windows-x64/Release/darkhephy.exe"
python -m pytest python --ignore=python/tests/release_checks
python -m pytest python/tests/release_checks
python python/release/classify_version.py origin/main HEAD
```

The pre-change engineering run accepted a new production throw and the regression fixture
failed on its zero exit code. The focused v145 native fixture failed with C2228 against the old Boolean executable
probe and C2039 against the old optional PE reader.

- All 38 policy fixtures passed. The broader engineering and build-check selection returned
  182 passed and seven skips. The working-tree release engineering gate reported zero
  blocking findings, legacy identities or temporary exceptions. Formatting and whitespace
  checks passed, and the CPP-08 historical inventory regenerated byte for byte.
- The Windows x64 Release solution built with MSVC v145 and code analysis without reported
  warnings or errors. MSTest returned 281 passes and 11 opt-in skips, with zero failures or
  blocked cases. ENG-04 passed all six cases on the retained 0.6.32 binary and all six on
  0.6.33. The baseline SHA-256 was
  `F992A5E9F09FBFB412CC7D591074F55499C18CAE1F0CEB30A44D2F4818AC143C`.
  The candidate SHA-256 was
  `6AC7433E8B42A0E12537E086F7FECB4BD9956D1DCCF0067A006C5CC834DA9ACF`.
- Windows Release parity reconciled 50 targets, 196 sources, 114 dependency edges,
  20 archives and 75 standalone headers. The existing compiler mode, virtual adapter and
  exception-unwinding controls passed. The new compiler controls passed with v145 and
  Windows-targeting Clang 22.1.3. Both compilers diagnosed the discarded value and void probes
  and compiled the checked access and conditional construction control.
- Python 3.14.3 and pytest 9.2.0 returned 764 passed and 75 skipped in the non-release suite,
  including engine substitution and link isolation. The Perforce source module emitted
  16 existing Python 3.14 deprecation warnings. The offline release selection returned
  70 passes in a separate process.
- Linux and macOS Release MSBuild evaluations on Windows each reconciled 27 targets,
  121 sources, 63 dependency edges and 20 archives. Native Linux and macOS builds, hosted
  quality and native checks, Windows Debug and ASan, and the opt-in live paths remain
  outside local verification.

Local logs and test reports are in the ignored `out/cpp13/` directory of the reusable checkout.

## CPP-14 handoff

Reconcile the current source inventory, exact catch and noexcept reviews, compiler-mode
and standalone header evidence, Windows MSTest, ENG-04, synthetic-engine isolation,
and the existing Natvis and remaining hosted matrix evidence against the scorecard.
Host projections cover evaluation only. Carry the live Unreal, UGS, SMB, HTTP, production
Perforce, elevated managed installation and restart, large ZIP64 and release-host
qualification into Phase G as applicable. [Phase F roadmap](milestone-7-engineering.md#phase-f--c-conventions-rtti-and-explicit-errors)
