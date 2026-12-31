# Milestone 7 engineering roadmap

Target 0.7.0. The [engineering constitution](engineering-constitution.md) sets the decision rules and [architecture ownership](architecture-ownership.md) defines the target graph and current gaps. [Milestone 6 acceptance](milestone-6-acceptance.md) records the 0.6.0 qualified baseline. Follow the order below, with one PR per task and maintainer review before taking up the next task. Each row's proof is the handoff to the next row unless a later consumer is named. Review the complete scorecard before the milestone release.

## Ordered tasks

| Task | Owner | Acceptance and handoff |
| --- | --- | --- |
| ENG-01 Constitution and matrix | Engineering maintainer | Review linked decisions, graph, observed gaps, 25 tasks and measurable gates. Hand the limits and dependency rules to ENG-02. |
| ENG-02 [Quality checks baseline](engineering-quality.md) | Engineering maintainer | Publish reproducible syntax metrics, include and reference policy, duplication checks and violation inventory with owners. Demonstrate deliberate violations fail and existing debt can only decrease absent an approved temporary exception. |
| ENG-03 Shared build inventory and parity | Build owner | Use one MSBuild inventory of targets, sources and dependencies. Compare the inventories consumed by Windows, Linux and macOS with only declared platform deltas. Build all three targets and pass the parity check. |
| ENG-04 [Characterization](milestone-7-eng04-characterization.md) | QA owner | Record baseline positives and failures for formats, CLI, operations, planning, provisioning and receipts. Retain a reproducible 0.6.0 performance comparison baseline and the evidence locations for DIST-02. |
| ENG-05 [Split tests and optional reporting](milestone-7-eng05-qualification.md) | QA owner | Assign tests to owning MSTest and pytest suites, reconcile discovery and coverage of the characterization cases, and exercise skipped, blocked and completed qualifications. |
| CORE-01 Models and named facts | Core model owner | Extract typed identifiers, enums and named facts. Prove serialization, diagnostics and receipt compatibility through the characterization suite. |
| CORE-02 Platform | Platform owner | Isolate native process, filesystem, environment and clock effects. Exercise child cancellation, exit handling, paths and state isolation on applicable hosts. Provide portable ports to subsequent extractions. |
| CORE-03 Syntax | Language owner | Separate tokens, grammar and AST. Verify both formats, source spans and invalid syntax against the baseline without binding providers. |
| CORE-04 Semantics | Language owner | Separate binding, types, inputs, scopes and module resolution. Verify valid definitions and diagnostics with test descriptors independent of production engines. |
| CORE-05 Planner | Workflow owner | Move ordering, step eligibility and plan identity behind typed boundaries. Prove deterministic plans and no tool execution during planning, and remove direct Perforce and transport dependencies. |
| CORE-06 Environment and provisioning | Environment and Provisioning owners | Separate requirement evaluation from authorized setup. Characterize ready, preparable and blocked behavior, grants, restart and child activation. Deliver reusable readiness and setup contracts. |
| APP-01 Engine contracts | Engine contract owner | Define segregated describe, probe, lower and collect ports. Verify unsupported and blocked outcomes and preserve UE operation mapping. Hand fixtures to APP-03 and QA-02. |
| APP-02 Application use cases | Application owner | Route command orchestration through injected ports. Use characterization to compare outputs and failure behavior at each command entry. |
| APP-03 Execution | Execution owner | Move step sequencing, cancellation and evidence collection. Verify effects stop after a failed step and collected evidence is traceable to plan and operation. |
| APP-04 Thin CLI | CLI and Application owners | Limit CLI to input, presentation and exit mapping. Isolate production wiring and verify adapter selection exists only there. |
| ADP-01 Artifacts | Artifact owner | Separate product identity, verification and receipts from delivery, and prove verified replay plus rejection of mismatches. Deliver transport ports to ADP-02. |
| ADP-02 Storage | Storage owner | Isolate directory/SMB and HTTP implementations. Verify copy/move, conflict, confirmation and replay semantics. Mark changed live paths for DIST-02. |
| ADP-03 Git and Perforce | Source owner | Isolate provider evidence and scoped P4 effects. Characterize pinned snapshots and show clean, dirty and unknown Git in doctor, plan and receipts with unchanged failure rules. |
| ADP-04 UE discovery | Unreal owner | Separate project, engine identity and target discovery from build execution. Cover Launcher, source and invalid discovery evidence and hand typed targets to ADP-05. |
| ADP-05 UE build and package | Unreal owner | Isolate UBT/UAT/editor invocation and native evidence. Compare arguments, ordinary outputs and strict package verification including negative cases. |
| ADP-06 [UGS](milestone-7-adp06-ugs.md) | Distribution owner | Separate archive, application publication, config and reuse from Unreal through ports. Revisit historical selection and rollback evidence, and flag changed delivery paths. |
| QA-01 Smoke correctness | QA and Unreal owners | Exercise completed passing nonzero results and rejection of zero, absent, malformed, incomplete or failed results, including process exit zero. |
| [QA-02 Synthetic substitution](milestone-7-qa02-conformance.md) | QA and Engine contract owners | Exercise the same workflow body by replacing only its engine resource. Prove positive and negative conformance in a test build with no Unreal linkage. |
| [QA-03 Natvis and quality remediation](milestone-7-qa03-quality.md) | QA and Engineering owners | Verify representative debugger summaries and expansions, resolve baseline findings and exceptions, and obtain clean required checks and domain review. |

## Phase F · C++ conventions, RTTI and explicit errors

Start from the QA-03 merge and retain its evidence and required gates. Each task keeps its review and verification handoff. Compiler exceptions stay enabled throughout Phase F.

| Task | Owner | Acceptance and handoff |
| --- | --- | --- |
| CPP-01 [Conventions and inventory](naming-and-includes.md) | Engineering maintainer | Approve the naming, directory and include rules. Reconcile the [migration inventory](cpp-01-migration-inventory.md) with the QA-03 base and give CPP-02 the staged path and include map. |
| CPP-02 Public layout and logical includes | Build and Engineering owners | Flatten public directories and migrate includes on the intermediate paths. Verify the generated build map, IDE setup, standalone headers, architecture checks and all-host parity. Preserve per-revision version lookup. |
| CPP-03 Production filenames | Domain and Build owners | Apply final native production names and update inventory, includes, commands and live references. Preserve host selections and archive boundaries. Compare parity, architecture and behavior evidence. |
| CPP-04 [Test and Python filenames](naming-and-includes.md#reproduce-migration-checks) | QA and Engineering owners | Apply the purpose-based paths and add automated naming, layout and include checks with negative fixtures. Reconcile MSTest and pytest discovery, import resolution, CI and release entry points. |
| CPP-05 [RTTI audit](cpp-05-rtti-audit.md) | Engineering and domain owners | Inventory production RTTI uses, dependencies and build settings by host. Trace each use to its behavior and record test and replacement owners. |
| CPP-06 [Typed RTTI replacements](cpp-05-rtti-audit.md#cpp-06-handoff) | Domain owners | Replace production type inspection with typed alternatives at the owning boundaries. Keep required virtual interfaces and selection behavior. Verify positive and negative cases from CPP-05. |
| CPP-07 [Disable production RTTI](cpp-07-production-rtti.md) | Build and Engineering owners | Disable RTTI for production on Windows and Linux. On macOS, retain RTTI for the system exception ABI and verify the source with RTTI disabled. Keep virtual interfaces and compiler exceptions enabled. Verify host builds, ABI-facing dependencies, isolation and gates. |
| CPP-08 [Shared result and error contract](cpp-08-result-contract.md) | Core and QA owners | Establish one shared C++20 header-only result target with `dh::Result<T>`, `dh::Result<void>` and `dh::Error` in `src/result/public/result.hpp`, included as `<result/result.hpp>`. Use typed errors and `[[nodiscard]]` results without duplicate aliases. Verify success, failure and void in MSTest and compact/expanded Natvis. Inventory exception sites, owning seams and justified dependency catches. [Exception audit](cpp-08-exception-audit.md) |
| CPP-09 [Core result migration](cpp-09-core-results.md) | Core owners | Migrate model and build policy, syntax, language and workflow to explicit results at fallible seams. Preserve diagnostics, formats and deterministic plans through characterization. |
| CPP-10 [Platform and dependency result migration](cpp-10-platform-dependency-results.md) | Platform, Environment, Provisioning and Source owners | Migrate platform, environment, provisioning and source control, including repository-owned I/O. Translate throwing dependencies at their boundaries while preserving setup, recovery and source evidence. |
| CPP-11 [Artifact and adapter result migration](cpp-11-artifact-adapter-results.md) | Artifacts, Storage, Engine Contracts, Unreal and UGS owners | Migrate artifact verification and storage providers, Unreal and UGS. Verify typed failure, receipts, stop behavior and publication or replay verification. |
| [CPP-12 Application, execution and CLI result migration](cpp-12-command-execution-results.md) | Application, Execution and CLI owners | Propagate explicit errors through command use cases, effect sequencing and rendering. Preserve exit codes, diagnostics and linked adapter isolation. |
| [CPP-13 Explicit error enforcement](cpp-13-explicit-errors.md) | Engineering and domain owners | Enforce explicit results for fallible internal operations including own I/O. Check `noexcept` only where guaranteed safe, and justify catches that translate throwing dependencies at the boundary. Add checks and negative fixtures, retaining compiler exception support. |
| [CPP-14 Phase F audit](milestone-7-cpp14-phase-f-audit.md) | Engineering and QA owners | Reconcile final paths, RTTI, explicit errors, exceptions, Natvis and all regression evidence against the scorecard. Carry the candidate evidence and remaining live qualification into Phase G. |

## Phase G · Qualification and release

| Task | Owner | Acceptance and handoff |
| --- | --- | --- |
| DIST-02 Qualification, audit and 0.7.0 | Release maintainer | Complete every scorecard row, audit the candidate and prepare the milestone release through the contribution and release policy. Record blockers if any gate cannot close. |

## Acceptance scorecard

All rows start **pending** for 0.7.0. Record green only after the owner and reviewer link reproducible evidence for the release candidate. Log the candidate SHA, commands and fixtures, host/tool versions, expected and observed results, limitations and reviewer. Use immutable CI artifacts, reports or retained live receipts where available. A red or blocked required row prevents milestone sign-off.

QA-03 records zero local debt and exceptions, representative compact and expanded views in Visual Studio, and the Windows verification results. The QA-03 evidence records the status of hosted checks and domain review at the time of that audit. Phase F adds the CPP-14 audit. The release-candidate and live qualification rows remain pending for Phase G's DIST-02. [QA-03 evidence](milestone-7-qa03-quality.md)

The 0.6.37 F14-5 hosted qualification is **OPEN / BLOCKED**. The exact candidate lacks a successful three-host
record. The Task 02 evidence records the observed gates, retained artifacts and candidate handoff.
[M7-QUAL-02 evidence](milestone-7-exact-commit-health.md#scorecard-and-handoff)

| Gate | 0.6.0 baseline or gap | Green requires | Evidence owner |
| --- | --- | --- | --- |
| Architecture and ownership | Coupling and undeclared edges listed in the [baseline](architecture-ownership.md#observed-in-060) | Zero disallowed includes, private header crossings, core references to concrete providers, cross-domain cycles or OS leakage. Reconcile the include and build graphs with the matrix. Test that each rule rejects a representative fixture. Review the production composition root manually. | Engineering maintainer with domain owners |
| Size, complexity and duplication | No milestone scorecard baseline yet | Syntax-aware reports for all handwritten source and tests, zero ceiling violations and expired or outstanding exceptions, documented review of above-preferred values, and no unresolved actionable duplicate policy or code. ENG-02 records detector coverage and thresholds and demonstrates positive and negative checks. | Engineering maintainer |
| Formats and headers | Existing format checker and compiler warnings | Existing read-only formatter and per-language spacing checks pass. Exported headers compile independently in their supported configurations and pass visibility checks. Required source headers and include declarations follow the repository conventions. | Engineering maintainer |
| Build parity | Separate solution and Unix driver inventories | Shared MSBuild inventory reconciles project membership, direct edges, source sets and target outputs against all three host builds. All platform deltas are recorded and exercised. Release binaries report the candidate version. | Build owner |
| Native tests | MSTest domain DLLs on Windows | All owning Release MSTest suites run and pass with discovery counts and no unexpected omissions. [QA-02 records the synthetic target's MSVC linker inputs](milestone-7-qa02-conformance.md#build-and-isolation). | QA owner |
| Pytest | Existing CLI, release and qualification suites | Run the current compatible pytest against each host binary, retaining test counts, outcomes and explicit reasons for expected skips. Exercise optional reporting and Python tools under `python/`. | QA owner |
| Sanitizer and static analysis | Existing health jobs configure sanitizer and analysis | Retain passing ASan runs with relevant tests and clean required analysis runs, including MSVC code analysis, clang-tidy and warnings-as-errors builds. Reproduce and resolve findings before sign-off. | Engineering maintainer |
| Natvis | [Existing visualizers](../build/DarkHephy.natvis) | Validate the Natvis XML and build registration in CI. Record review of expanded and compact values in Visual Studio for representative complex, empty and unavailable states. Confirm safe bounded evaluation and no secret disclosure. | QA owner |
| Compatibility and conformance | Shipped contract and retained Milestone 6 fixtures | Candidate-versus-baseline characterization verifies formats 1/2, CLI behavior, receipt schemas and qualification outcomes. Review visible deltas against the three authorized changes. Review the [positive and negative substitution cases and Smoke verdicts](milestone-7-qa02-conformance.md). | QA owner with domain owners |
| Manual review and performance | 0.6.0 evidence established in ENG-04 | Review boundaries, SOLID/DRY/YAGNI, typed facts, diagnostics, failure/retry behavior and PR test evidence. Compare representative check, plan, preflight and package measurements with 0.6.0 on the same host, inputs and toolchain. Record repeated samples, median wall time, memory and cold/warm conditions. Investigate regressions over 10% against the baseline, record the cause and remediation or release maintainer disposition for each. | Engineering and Release maintainers |
| Live qualification and release | [Milestone 6 qualified cells](milestone-6-acceptance.md#acceptance-matrix) | Run real Harbor preflight and strict package on the candidate. Retain identity, completed Smoke report, package/scene/content verification, manifest, receipts and independent readback evidence. Replay retained source, UGS, SMB and HTTP evidence against candidate validation. Re-run affected live paths when behavior changed or retained evidence is insufficient and link results per exact configuration. | Release maintainer with Unreal, Source, Distribution and Storage owners |

Add automated gates to [project health](../.github/workflows/health.yml) as their owning tasks land, and keep the release workflow's existing checks and classifier. Record manual and live evidence in the DIST-02 PR or its linked qualification record. Use the [project release workflow](../CONTRIBUTING.md#release-delivery-and-recovery) when the complete scorecard supports a milestone version.
