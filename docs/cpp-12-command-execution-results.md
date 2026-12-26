# CPP-12 command and execution results

CPP-12 closes the Phase F.3 application migration from main at `996fe3e`.
The patch version moves from 0.6.31 to 0.6.32. DIST-02 owns the 0.7.0 release.

| Owner | Checked boundary |
| --- | --- |
| Application | Definition reads, public input binding, init and UGS config writes, workflow observation, worker readiness and publication authorization return the shared result. Structural checks still leave environment inputs unresolved. Profile reads and secret invocation preserve grant scope and private response cleanup. |
| Execution | Effect and preparation callbacks return checked outcomes. The execution report retains its first typed failure, attempted step status and any engine evidence already recorded. Native process exits and collection outcomes remain distinct report fields. |
| Production composition | Source setup, managed machine recovery, cancellation registration, publication effects, and production adapter calls check results before proceeding. The run writes available environment evidence before forwarding its failure. Managed recovery evidence remains a command report with its existing exit mapping. |
| CLI | The six commands preserve parser order, diagnostic streams, report formatting, and exit mapping. The parser and presenters check their own conversion and output results. Production provider selection remains at startup. The synthetic engine still enters through test-only composition. |

The [CPP-08 site inventory](cpp-08-exception-sites.md) records the historical
baseline. CPP-12 removes the temporary result-to-exception header and its
registrations. The Workflow planning, Provisioning machine callbacks and
Windows store-lock checkpoint consume typed results directly.

The existing CPP-08 syntax and lexer inventory gives these production counts.
Each cell lists throw or rethrow, catch, try, and noexcept sites in that order.

| Owner | CPP-08 | Main at `996fe3e` | CPP-12 |
| --- | --- | --- | --- |
| Application | 52 / 3 / 3 / 0 | 52 / 3 / 3 / 0 | 0 / 0 / 0 / 0 |
| CLI | 9 / 3 / 1 / 0 | 14 / 3 / 1 / 0 | 0 / 3 / 3 / 0 |
| Production composition | 49 / 6 / 6 / 0 | 48 / 11 / 7 / 0 | 0 / 0 / 0 / 0 |
| Execution | 5 / 1 / 1 / 0 | 5 / 1 / 1 / 0 | 0 / 0 / 0 / 0 |

## Dependency boundaries

CLI catches filesystem encoding failures around argument-path construction and
path presentation. Platform contracts catch filesystem encoding failures around
their UTF-8 conversion calls. Unreal catches a filesystem encoding error at
UTF-16 manifest path construction. Git catches the standard library's
random-device failure while selecting a scratch directory. Compiler exceptions
remain enabled. The [CPP-07 compiler mode](cpp-07-production-rtti.md) still
governs RTTI and macOS system exception interoperability.

## Local verification

- Red used the native first-failure case against the former Execution interface.
  MSVC v145 rejected the typed step callback with C2664 and the old
  `std::exception_ptr` report field with C2039. The first green run passed all
  10 Execution tests, including retained evidence during cancellation and
  checkpoint failure before dispatch.
- The preserved 0.6.31 CLI passed all six ENG-04 characterization cases. Its
  SHA-256 was
  `0CA5C68DE734C4882D4ABF5D5ACC79624339AAF810E9F3B2D6F7F649EF6541E1`.
- The analyzed Windows x64 Release solution built with MSVC v145 and returned
  zero warnings and errors. All six ENG-04 cases passed on the 0.6.32 binary.
  Its SHA-256 was
  `E8B7A86DF701BF53C2305D841D352EC2C3BD717B53A8F507BDCE7CAD12C29273`.
- ENG-05 reported 280 MSTest passes and 11 opt-in skips, with zero failed or
  blocked cases. The release engineering gate reported zero blocking findings
  and zero exception records. Formatting and whitespace checks passed.
- Python 3.14.3 and pytest 9.2.0 reported 726 passes and 75 skips in the
  non-release suite, including the three QA-02 link-isolation checks, controlled
  readiness and installer cases, and Unreal process interruption. All 70 offline
  release tests passed in a separate process.
- The controlled publication run passed 31 cases, including 17 disposable
  loopback Perforce 2025.2 cases, 13 loopback HTTP cases, and the local directory
  interruption and competing-publisher case. The Perforce source module reported
  16 existing Python 3.14 deprecation warnings.
- Windows Release parity reconciled 50 targets, 196 sources, 114 dependency
  edges, 20 static archives and 75 standalone public headers. The compiler
  controls verified `/GR-` and `/EHsc`, virtual adapter dispatch, checked
  execution failure propagation and standard-library exception unwinding.
- Linux and macOS MSBuild Release projections, evaluated on Windows, each
  reconciled 27 targets, 121 sources, 63 dependency edges and 20 archives.

Native Linux and macOS execution, Windows Debug and AddressSanitizer, live
Unreal, mounted SMB, live HTTP, production Perforce, elevated machine install
and restart, and opt-in large ZIP64 cases were outside this local run.

Local logs are stored under ignored `out/cpp12` in the reusable checkout.

## PR 112 build corrections

The [original Native health run](https://github.com/ocarizr/dark-hephy/actions/runs/51594597361)
failed on the Ubuntu build and quality jobs. The Ubuntu compiler rejected the
HTTP metadata lambda's capture of a structured binding. A checked helper now
receives the property directly. Clang's missing-field diagnostic exposed a
lifecycle projection error that placed the package blocker under the editor
command label. The projection now names its fields, including the editor
launch and package blockers.

The CLI regression passed on the 0.6.31 baseline, failed on the original PR
binary, and passed after the correction. Windows-targeting Clang 22 reproduced
the missing initializer and passed strict syntax and clang-tidy checks on both
affected translation units after the correction. The analyzed v145 Release
build reported zero warnings and errors. MSTest reported 280 passes and 11
opt-in skips. The 33 focused pytest cases passed, covering source readiness,
engine conformance, ENG-04 and loopback HTTP. The release engineering and
formatting gates passed. Native Unix verification runs in the hosted workflow.

## CPP-13 handoff

[CPP-13 records the enforcement and reviewed scopes](cpp-13-explicit-errors.md).
Review the narrowly scoped dependency translations above and enforce explicit
internal error propagation with positive and negative policy fixtures.
Preserve deliberate absence in optional observations, native exit codes,
domain report fields and checked access to both result alternatives. Carry
live qualification and hosted host coverage into the remaining milestone
gates.
