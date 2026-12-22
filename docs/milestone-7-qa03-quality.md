# QA-03 Natvis and engineering quality

The QA-03 candidate is based on `077edae`, the QA-02 merge. The release classifier
requires patch version 0.6.22. The local acceptance checks for zero debt and Visual Studio
inspection are complete. Hosted health and domain review remain Phase E sign-off gates.
[Acceptance scorecard](milestone-7-engineering.md#acceptance-scorecard)

## Debt review

ENG-02 measured the following counts per finding identity. An identity can cover multiple
occurrences. The working inventory and checked-in baseline now contain zero identities.
The exceptions register is empty.

| Rule | QA-02 merge | QA-03 checkpoint | Final | Disposition |
| --- | ---: | ---: | ---: | --- |
| Native platform | 87 | 86 | 0 | Moved generic OS observations and effects behind Platform Services, registered host-specific entry and provider sources, and corrected ownership of private Windows provisioning trust boundaries. |
| Project edge | 10 | 5 | 0 | Removed stale test and composition references, routed recipe projection through Application and linked consumers to separate Environment and Content Policy contract archives. |
| Include edge | 1 | 0 | 0 | Workflow conformance uses its own descriptor fixture. QA-02 still exercises production-independent adapter substitution. |
| Complexity | 19 | 5 | 0 | Separated protocol parsing, staged archive validation, managed recovery and installer decisions, and qualification evidence checks. |
| Physical file lines | 2 | 1 | 0 | Separated source expectation derivation from staged Unreal parsing and managed process, input and journal effects from the provisioning procedure. |
| Physical callable lines | 11 | 6 | 0 | Named distinct phases in archive validation, installer execution, fixture setup and qualification readback. |
| Nesting | 5 | 0 | 0 | Extracted statement traversal, archive writing, fixture-server readiness and per-blob output. |
| Total | 135 | 103 | 0 | Zero exception records. |

The artifacts MSTest project imported Language and Workflow for five integration tests.
Those cases now run in the existing directory integration target with their original
names and assertions. Its Unreal reference was stale. Production composition's direct
Content Policy and Language references were redundant. The five remaining project edges had
real callers. Composition now gets the recipe projection from Application. Language links
portable content-policy normalization and version parsing. Workflow and Unreal link portable
recipe resolution. The exact QA-02 MSVC archive read set requires the contract archives and
continues to exclude Unreal and Platform Services. The isolated CLI tests keep their original
project dependencies.

Native Windows SDK calls for registry and PE observation and session locking now use
typed platform ports. The Windows ZIP-pinning implementation shares the platform's Windows
handle-lifetime helpers and retains the pinned-handle rename. Host-specific CLI arguments,
packaging fallbacks and native fixtures use inventory-selected translation units. Eight private
provisioning trust-boundary units have exact owner and Windows x64 registrations. The
checker distinguishes these existing ownership assignments from mixed-host leakage and
forbids use of their native headers outside the boundary. It also derives private fixture
ownership from its owning test project and checks separately compiled contract edges. Tests
exercise allowed registration plus wrong owner, wrong host, missing registration, portable
header crossing and links from portable contract archives to implementations.
[Ownership and dependencies](architecture-ownership.md#qa-03-ownership-review)
[Engineering detector coverage](engineering-quality.md#architecture-enforcement)

ENG-02 reported 631 above-preferred advisories at the base and 649 at the candidate. They
include Unreal staged interpretation and optional qualification setup. The 578-line staged
parser keeps Pak and IoStore's distinct record and failure cases and shares path and mount
validation. Pak parsing is 62 lines at complexity 14 and IoStore parsing is 42 lines at
complexity 12. Provisioning retains separate journal, protected-input, installer and decision
units. Typed values separate observed PE, registry, Windows version and host facts from
domain interpretation. The Perforce review tool retains distinct case-alias, operator-exclusion
and supplemental-attestation validation. The full gate found zero exact callable duplicates.
Owner review of abbreviated fragments, cross-language policy duplication and publication or
recovery behavior remains part of milestone sign-off.

## Natvis audit

The original 109 declarations included three duplicate type registrations. This revision retains
one registration per type, removes the obsolete CLI preparation record and anonymous Unreal
build-report entries, and fixes namespace moves in the environment run and Unreal build evidence.
The 127 registered views cover the following domains.

| Domain | Representative views |
| --- | --- |
| Models, syntax and Language | Source spans, syntax entry and declarations, Definition, Pipeline and Variable. Generic Located values show their span. |
| Build and Workflow | Build specifications and identities, selected scenes and plans, package and publication bindings. |
| Engine, Unreal and Execution | Probe, identity, available build variants, lowering, completed operation, typed build and package evidence, completed Smoke and step results. |
| Environment and Provisioning | Requirements, version constraints, readiness, preparation results and machine recovery. |
| Content, artifacts, transports and UGS | Policy and findings, inventory manifests, archive evidence, receipt states and publication settings. |
| Application, source and platform | Run and planning reports, source snapshot and Git cleanliness, process output mode, protected response and secret binding summaries. |

Sensitive objects use named, restricted expansions. Credential response buffers, process
arguments and environment values, HTTP headers and request metadata, receipt bodies and
DSL literal values stay outside the views. Count and presence expressions use fields from
the MSVC v145 STL. No expression calls into the debuggee. Archive and engine paths have
empty or unavailable states. A passing Smoke label requires the passing enum, a nonzero
count and nonempty report and log paths. Debugger visualization has no role in accepting a
runtime result.

## Visual Studio debugger observations

Visual Studio 2026 Community 18.13.2 loaded the linked Natvis file in a disposable MSVC x64
Debug executable. The debugger paused at `__debugbreak()` and displayed the invented values
below in Locals. The fixture registrations and source are retained in ignored
`out/qa03-natvis/`. No existing project was opened for this check.

| Fixture | Compact text observed | Expanded fields observed |
| --- | --- | --- |
| Completed Smoke | `3 passed` | `Outcome = Passed (1)`, `Executed tests = 3`, `Report path = L"synthetic-report.json"` and `Log path = L"synthetic.log"`. |
| Invalid and unverified Smoke | `Invalid Smoke evidence`, `Unverified Smoke evidence` | Compact state checks. |
| Engine probe and installation | `Engine probe with 0 blockers`, `Engine installation unavailable` | Compact state checks. |
| Source evidence | `Byte 7 (2 bytes)`, `Source unavailable` | Compact state checks. |
| Populated and empty archive receipts | `Archive receipt`, `Empty archive receipt` | Empty receipt exposed `Key length = 0`. |
| Child process request | `Child process (Inherit (0))` | `Output mode = Inherit (0)` and `Timeout = 0 milliseconds`. The Natvis children excluded process arguments and the invented marker. |
| Execution | `"qa" (Windows (0)) Succeeded (0)` | Compact state check. |

The debugger check sampled representative states. Schema validation, registration tests
and sensitive-expression checks cover the entire declaration file.

## Local verification

| Check | Result |
| --- | --- |
| ENG-04 Windows characterization | Six passed on 0.6.21 from the reusable base build and six passed on the 0.6.22 Release build, including the QA-01 invalid-report delta. |
| Release with code analysis | Visual Studio 18.13.2, MSVC v145 14.52.37025, x64 Release, shared warnings-as-errors settings and `/p:RunCodeAnalysis=true`. The executable reported 0.6.22. |
| Native MSTest | 250 cases across 20 Release DLLs. ENG-05 classified 239 passed and 11 optional skips. |
| Pytest | Python 3.14.3 and pytest 9.2.0 from the existing dependency cache. 735 passed, 73 expected skips and zero failures. Includes the QA-02 graph and linker isolation, CLI and release contracts and optional qualification reporting. |
| Windows build parity | 48 targets, 178 sources, 113 dependencies, 20 static archives and 74 independently compiled public headers. MSBuild evaluated the shared Natvis item once for every native project. |
| Linux and macOS projections | MSBuild evaluated 26 targets, 113 sources and 63 edges for each host. Native execution on those hosts remains pending. |
| Formatting and engineering | Cross-language formatting and block spacing passed. Release ENG-02 evaluated 510 files with 649 preferred-limit advisories, zero legacy identities, zero exceptions and zero blocking findings. |
| Natvis validation | The installed Visual Studio 18 schema accepted all 127 declarations. The initial tests reproduced duplicate registration and missing guarded and protected views. Tests reject malformed XML, duplicate visualizers and missing, wrong or duplicate evaluated registration. |
| Windows analysis and ASan | Visual Studio clang-tidy 22.1.3 passed on 29 changed Windows production translation units. The x64 Release ASan run recorded 126 native passes and eight opt-in skips across managed provisioning, Unreal, Workflow and directory integration, plus 20 pytest passes for ENG-04 and Natvis checks. |

Local commands and machine-readable results are retained under ignored `out/qa03-*`.
Hosted Windows, Linux and macOS health, including the Linux clang-tidy and ASan job,
and domain owner review remain pending. This Windows test host has no WSL installation
for native Linux execution.

## DIST-02 handoff

Following the [Phase F audit](milestone-7-engineering.md#phase-f--c-conventions-rtti-and-explicit-errors),
Phase G's DIST-02 owns the release-candidate comparison, real Harbor completed Smoke, Launcher and pinned-source
strict package and content evidence, live source and publication readback, performance
sign-off and the 0.7.0 version decision.
[QA-02 handoff](milestone-7-qa02-conformance.md#dist-02-handoff)
