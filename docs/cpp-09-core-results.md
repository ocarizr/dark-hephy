# CPP-09 core result migration

CPP-09 starts at main commit `94493a5` (0.6.28). The candidate patch version is 0.6.29.
The [CPP-08 site inventory](cpp-08-exception-sites.md) continues to describe its original
CPP-07 base. The table reconciles that baseline with the CPP-09 owners after the migration.

| Owner | Baseline throw / catch / try | CPP-09 throw / catch / try |
| --- | ---: | ---: |
| Models | 4 / 0 / 0 | 0 / 0 / 0 |
| Build Specification | 13 / 0 / 0 | 0 / 0 / 0 |
| Content Policy and its contracts | 2 / 0 / 0 | 0 / 0 / 0 |
| Syntax | 6 / 0 / 0 | 0 / 0 / 0 |
| Language | 25 / 0 / 0 | 0 / 2 / 2 |
| Workflow | 47 / 3 / 3 | 0 / 7 / 7 |
| Total | 97 / 3 / 3 | 0 / 9 / 9 |

The existing Models `noexcept` on the host-target declaration remains the sole explicit
`noexcept` in these owners. The shared [Result API](cpp-08-result-contract.md) is unchanged.
The adjacent engine contract now returns typed results for build identity and the content-policy
scene precondition.

Syntax observers return `Result<void>` and run before the next token where the grammar
already published an event. This preserves the first contextual or grammar failure. Language
uses checked deferred-field reads, scalar alternatives and bounded interpolation offsets.
The remaining variant visits classify and lower parser-owned scalar data. The alternatives have
nonthrowing moves, and source-dependent reads check the selected alternative before accessing it.
Module imports retain canonical-path reuse and lexical visibility. Native path conversion
and stream status propagate through the same binding result.

Content policy still records the first rule issue with its field and optional path index.
The language binder uses that evidence to build the diagnostic at the original byte location.
Model JSON uses checked field lookup and full numeric consumption. Optional lookups still
represent absence as a successful domain outcome. Workflow builds and validates ordered steps
before readiness inspection. It attaches the same source locations to qualification and
package-name failures and carries the same identity and policy values on success.

## Dependency boundaries and handoff

| Boundary | Translation and owner |
| --- | --- |
| Language `source_path.cpp` | The Platform path helpers use throwing standard filesystem encoding conversions. Each catch covers one conversion and maps `filesystem_error` to `IoFailure`. Module lookup and reads use filesystem and stream status. CPP-10 owns the shared Platform path API. |
| Workflow `package_binding.cpp` | The Artifact project-stem and default-name calls can fail during native path encoding, which maps to a typed path failure. The logical name validator still uses `invalid_argument`, which maps to `InvalidInput`. Package names keep their existing span and prefix. CPP-11 owns those Artifact APIs, including the path-component validation beneath the logical name validator. |
| Workflow `planning.cpp` | The target qualification callback still uses `invalid_argument` for unsupported input. The catch covers the callback invocation. Workflow handles its separate target attachment failure through `Result` and preserves the step span. CPP-11 owns the Unreal producing API and CPP-12 owns the composition callback. |
| Workflow `step_resolution.cpp` | The three Application planning callbacks still throw `invalid_argument` for invalid Editor or archive policy. Each catch covers one callback invocation and forwards its diagnostic as `InvalidInput`. CPP-12 owns the producing callbacks. |
| Later callers | Application, composition, execution, Artifacts, Unreal and UGS consume results through the temporary `<result/throwing_boundary.hpp>` adapter where their existing exception contract remains active. CPP-11 and CPP-12 remove those adapters as their callers migrate. CLI rendering translates name failures locally through its existing diagnostic contract. Perforce handles tagged JSON failure directly at the existing redaction boundary. CPP-10 retains ownership of the rest of Perforce response parsing. UGS retains its native missing-key diagnostic at the receipt boundary for CPP-11. |

The remaining fallible observations through caller-provided environment, source and preparation
callbacks keep their existing contracts until CPP-10 through CPP-12. The catches above cover
specific recoverable dependency errors. Allocation, length and other unexpected library failures
can still propagate through the existing outer handlers.

## Local verification

- Red native build on the baseline APIs failed with MSVC C2039 when the new specification
  tests tried to inspect a typed result. The candidate passed 80 tests across the five owning
  suites, including the exact role failure span that precedes later publication validation.
  The isolated QA-02 synthetic-engine DLL passed all seven tests.
- ENG-04 passed all six cases against both retained 0.6.28 and the 0.6.29 candidate.
  The binary SHA-256 values are
  `6A4ED2CF6B7EC81143F3A7A844D9B011ED794E0E4421D158FD209BE5001779C2` and
  `38BB8487B062932E62AFEF7C6875C1FC9DD54968834A0179EB808311F21C03FE`, respectively.
- The full Windows x64 Release solution built with MSBuild 18.13.2, MSVC v145
  19.52.37032 and code analysis enabled. The candidate reported 0.6.29. The 21 native
  test DLLs reported 259 passes and 11 opt-in skips.
  Windows Release parity checked 50 targets, 183 sources, 114 dependency edges, 20 static archives
  and 75 standalone public headers. The actual compile and link checks verified `/GR- /EHsc`,
  the typed behavior probe and the synthetic engine’s Unreal-free link inputs.
- Both Unix Release MSBuild plans matched the shared inventory, with 27 targets, 117 sources,
  63 dependency edges and 20 archives per host. This is projection evidence from Windows.
- Python 3.14.3 and pytest 9.2.0 reported 726 passes and 75 skips for the non-release tests.
  The separate offline release run passed all 70 tests. The provisioning tests reported 16
  existing Python 3.14 deprecation warnings for `PurePath.is_reserved`.
- The release engineering gate found zero blocking findings, legacy debt or exception records.
  Formatting and the CLI and synthetic include isolation checks passed.

Native Linux and macOS builds and runtime tests, ASan, and live Unreal, installer, and storage
qualification were outside the initial local run. The existing macOS system exception ABI settings
still apply.

The CPP-08 inventory reproduced byte for byte at its historical revision. The same syntax-aware
scanner counted all nine dependency catches listed above in the CPP-09 owners. The
compatibility header contains four temporary throws for the later callers. CLI rendering
has two temporary throws for name rendering under its existing include boundary. Local command logs
and TRX and JUnit reports are under the ignored `out/cpp09/` directory.


## PR 109 portability correction

The Ubuntu compiler rejected constructing aggregate payloads from separate arguments to
`Result::success`. The affected calls now pass a brace-initialized payload, including build
identity and specification, parser values and preparation grants. MSVC Debug also diagnosed an unreachable success return after the invalid
environment-version failure. The local Debug build reproduced C4702 before the removal.
[Initial hosted run](https://github.com/ocarizr/dark-hephy/actions/runs/51362808870)

The corrected Windows v145 Debug build passed. All 21 native suites reported 259 tests
passed and 11 opt-in skips. ENG-04 passed all six cases, and the focused language and
typed parameter pytest selection passed all 55 cases. Debug and Release AddressSanitizer
parity each verified 75 standalone public headers and the configured RTTI and exception modes.
Clang 22.1.3 on Windows syntax-checked the corrected translation units and the UGS include
chain with warnings as errors. Formatting and the zero-debt gate passed. The Ubuntu and
macOS builds remain hosted checks.
