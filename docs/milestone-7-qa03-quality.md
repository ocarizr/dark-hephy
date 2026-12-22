# QA-03 Natvis and engineering quality

Phase E remains open. This draft covers the verified remediation on top of `077edae`, the
QA-02 merge. The release classifier requires patch version 0.6.22 for these changes.
[Acceptance scorecard](milestone-7-engineering.md#acceptance-scorecard)

## Debt review

ENG-02 measured 135 identities at the start. The final inventory retains 103 and zero
exceptions. Counts are per finding identity. An identity may cover multiple occurrences.
The ordinary gate accepts the measured reduction against trusted main. The release gate
still fails on the outstanding identities.

| Rule | Start | Candidate | Disposition |
| --- | ---: | ---: | --- |
| Native platform | 87 | 86 | The publication policy integration file had an unused Windows SDK include. Native implementation work remains. |
| Project edge | 10 | 5 | The ownership review below distinguishes stale references from dependencies still needed by linked code. |
| Include edge | 1 | 0 | Workflow conformance supplies a descriptor from its fixture. QA-02 still verifies production adapter substitution independently. |
| Complexity | 19 | 5 | Extracted endpoint authority, port and path validation, Unreal source and staged evidence interpretation, tool formatting checks and qualification report interpretation. |
| Physical file lines | 2 | 1 | Source expectation derivation now has its own Unreal translation unit. Pak and IoStore interpret staged evidence and still share path and mount validation. |
| Physical callable lines | 11 | 6 | Source generation, staged inspection and qualification readback use named operations with the original findings and error order. |
| Nesting | 5 | 0 | Extracted statement traversal, archive writing, fixture-server readiness and per-blob output. |

The artifacts MSTest project still linked Language and Workflow because it contained five
integration tests for operator grants and workflow publication. The tests now run in the
existing directory integration project with their original method names and assertions.
The Unreal reference in the artifacts test project was stale. Production composition's direct
Content Policy reference was redundant. Its direct Language reference duplicated the link
through Application, which owns parsing and workflow binding. The explicit Windows link,
Unix archive projection and assembled Windows archives are covered by build parity.

The five project edges that remain have concrete callers. Composition invokes Workflow's
environment recipe projection. Language invokes Content Policy normalization and Environment's
version parser. Workflow and Unreal both invoke Environment's recipe resolution. The matrix
allows a contract surface on the latter links. Their project references still name implementation
archives. Changes here require the owners to address the compiled boundaries and their callers.

The remaining native-platform inventory covers provisioning production and tests (61), Unreal
host and provider code and tests (20), artifact file operations (2), the shared host selector (2)
and CLI entry adaptation (1). The Windows-specific staging, token and journal operations are in
the provider and application paths documented in the ownership matrix. The inventory also
contains preprocessor host selection in mixed-host files. The checker still applies its existing
platform rules to those paths. The remaining file and callable ceilings are in provisioning's
archive scan, machine installer and recovery, provisioning fixtures, and HTTP or Perforce
qualification tests. The baseline retains each exact identity and owner.
[Ownership and dependencies](architecture-ownership.md#qa-03-ownership-review)

ENG-02 reported 631 above-preferred advisories on the base and 639 on the candidate. The
changed staged Unreal parser file is 578 lines. Pak parsing is 62 lines at complexity 14
and IoStore parsing is 42 lines at complexity 12. Their branch checks reflect distinct
record and failure cases. The readers share staged path validation. The Perforce review
tool's inventory and attestation dispatch each measure complexity 14. They retain separate
validation of case aliases, operator-reviewed exclusions and supplemental attestations.
The syntax-aware gate still checks exact duplicates. The outstanding advisories and manual
review of duplicated policy and public boundary use remain part of the scorecard.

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

## Local verification

| Check | Result |
| --- | --- |
| ENG-04 Windows characterization | Six passed on 0.6.21 from the reusable base build and six passed on the 0.6.22 Release build, including the QA-01 invalid-report delta. |
| Release with code analysis | Visual Studio 18.11.1, MSVC v145 14.51.36231, x64 Release. Built with `/p:RunCodeAnalysis=true` and the shared warnings-as-errors settings. |
| Native MSTest | 250 cases across 20 Release DLLs. ENG-05 classified 239 passed and 11 optional skips. |
| Pytest | Python 3.14.3, pytest 9.2.0 from the existing local dependency cache. 802 cases, 729 passed, 73 skips. The run includes QA-02 substitution and isolation, CLI and release contracts, and optional qualification reporting. |
| Windows build parity | 46 targets, 168 sources, 110 dependencies, 18 static archives and 73 independently compiled public headers. MSBuild evaluated the shared Natvis item once for every native project. |
| Linux and macOS projections | MSBuild evaluated 24 targets, 108 sources and 62 edges for each projection. Native execution on each host remains pending. |
| Formatting and engineering | Formatting and block spacing passed. Ordinary ENG-02 passed over 488 files. Release mode returned exit 1 with 103 debt findings. |
| Natvis validation | Visual Studio 18's installed schema accepted the candidate. The initial test run reproduced the duplicate registry and missing guarded and protected views. The tests reject malformed XML, duplicate visualizers and missing, wrong or duplicate evaluated registration. |
| Windows clang-tidy and ASan | clang-tidy 22.1.3 passed on the modified native production files. The separate x64 Release ASan solution ran 24 targeted pytest tests and 95 native passes with six expected skips across Unreal, Workflow and directory integration. |

Local logs and reports are retained under ignored `out/qa03-*`. The required hosted Windows,
Linux and macOS health results, including the Linux clang-tidy and ASan job, remain pending.
WSL is unavailable on this Windows test host. Domain owner approval and live release
qualifications remain pending.

## Visual Studio verification still required

A separate x64 Debug fixture using only invented strings built successfully under
`out/qa03-natvis/qa03-natvis.vcxproj`. Visual Studio opened to its start window. Desktop
automation could not activate the window to open the fixture after retrying. No compact or
expanded debugger values were observed.

1. Open the disposable fixture project in Visual Studio 18 and select Debug x64. It registers
   `../../build/DarkHephy.natvis` and stops at `__debugbreak()`. Start it with F5 and open Locals.
2. Confirm `passing`, `invalid` and `unverified` read `3 passed`, `Invalid Smoke evidence`
   and `Unverified Smoke evidence`. Expand each and check the typed outcome, executed count
   and report and log paths.
3. Compare `ready` and `unavailable`, `source` and `empty_source`, and `receipt` and
   `empty_receipt`. Check the missing installation, source and receipt labels and the relevant
   expansions with the fixture's known fields. Expand `execution` and check the empty step list.
4. Expand `request` and `receipt`. Verify they show only the named safe children and that the
   invented payload marker is absent from both compact and expanded views. Record the Visual
   Studio version and the visible values. Use the same fixture with all opt-in qualifications unset.

## DIST-02 handoff

Before advancing Phase E, resolve the remaining ENG-02 findings, pass the zero-debt gate,
retain the debugger verification above, and obtain reproducible hosted health and domain review
evidence. DIST-02 owns the released-candidate comparison, real Harbor completed Smoke, Launcher
and pinned source strict package and content evidence, live source and publication readback,
performance sign-off and the 0.7.0 version decision.
[QA-02 handoff](milestone-7-qa02-conformance.md#dist-02-handoff)
