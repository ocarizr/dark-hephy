# Engineering constitution

Milestone 7 targets 0.7.0. These decisions govern the refactor from the [0.6.0 acceptance baseline](milestone-6-acceptance.md). The [architecture matrix](architecture-ownership.md) defines the allowed dependencies. The [roadmap and scorecard](milestone-7-engineering.md) assign delivery and require evidence before release.

## 1. Build a modular monolith

Use domain-driven design and ports and adapters inside one native CLI process. Give each independently owned domain or production adapter a C++20 static library in [DarkHephy.sln](../DarkHephy.sln) and an owning native MSTest project. Use header-only targets where a contract has no implementation. Keep closely related responsibilities in focused implementation files in the same library. Extract a library when it has its own policy or independently testable boundary. Keep control flow explicit and use the domain's vocabulary at its public boundary.

The Visual Studio solution with MSVC v145 is authoritative for Windows. Keep MSBuild on every supported host, using the native Clang toolchain through [build/native.proj](../build/native.proj) for Linux and macOS. Both entry points consume the shared MSBuild inventory, with explicit platform-specific source sets and parity checks. Use MSBuild directly and keep CMake outside the build. CLI host support and live engine qualification remain separate claims.

## 2. Put policy behind typed contracts

The CLI translates arguments, presents results and maps exit codes. Application use cases orchestrate commands. Language parses and binds definitions. Workflow validates and orders a plan. Execution runs the plan, handles cancellation and collects results. Pass explicit dependencies into those layers. The production composition root alone constructs, selects and wires concrete engines, providers and platform services. A resource selects a logical provider through the injected boundary.

Keep engine ports capability-scoped. Describe advertises capabilities and required inputs, probe returns availability and observed facts, lower turns a supported operation into an executable specification, and collect interprets native results into typed evidence. Separate capability, environment readiness and operation outcome. Unsupported operations are explicit. Planning can consume typed probe facts and lowered specifications without launching engine work. Execution owns effect sequencing and generic collection, while the engine adapter interprets native logs and outputs. [Engine design](engines.md#adapter-interface) · [Runtime design](runtime.md#planner-and-executor)

Prove the boundary with a test-only synthetic engine and a test composition root with zero Unreal linkage. Given the same workflow body and inputs, change only the engine resource. Show that both resource choices bind and plan through the same path, and that the synthetic path executes and collects without a UE installation. Cover capability advertisement, probe, lowering, successful execution, ordered collection and evidence. Also cover unsupported capabilities, blocked prerequisites, native operation failure and missing or invalid evidence. Verify downstream work stops where required. Leave production Unity and plugin infrastructure outside this milestone.

## 3. Preserve the product contracts

Preserve format 1 and 2 definitions and diagnostics, the CLI arguments, output and exit behavior, receipt and report contracts, and existing qualification. Compare actual behavior against 0.6.0 through characterization. Record added fields and visible behavior deltas in the PR. The only intentional behavior changes scheduled here are:

- QA-01 requires a completed, valid Unreal Automation Smoke result with a nonzero executed test count and a passing outcome. Missing, malformed, incomplete, zero-test and failing results fail the Smoke step even if the process exits successfully.
- ENG-05 reports a qualification as skipped when optional and unrequested, and blocked when requested but prerequisites are missing. Surface the reason and distinguish both from a completed result.
- ADP-03 reports clean, dirty or unknown Git status in doctor, plan and receipts. Unavailable evidence yields unknown. Dirty or unknown status adds no failure or restriction to existing commands.

[Format 2 and compatibility](language-format-2.md) · [Public command surface](runtime.md#public-command-surface) · [Milestone 6 evidence](milestone-6-acceptance.md)

## 4. Keep code readable and testable

Apply clean code and SOLID where they clarify responsibilities, substitution and dependency direction. Keep one authoritative representation for business rules and eliminate duplicated policy (DRY). Use YAGNI to avoid unused abstraction and speculative services. Prefer typed enums, identifiers and small value objects for domain concepts. Give facts and thresholds names owned by the domain that interprets them. Review the whole call path before extracting repeated logic.

| Metric | Preferred | Ceiling |
| --- | ---: | ---: |
| Physical lines per file | 300 | 600 |
| Physical lines per function | 40 | 100 |
| Cyclomatic complexity per function | 10 | 15 |
| Control-flow nesting per function | 3 | 4 |

Apply the limits to handwritten production and test code, including tooling. Count all physical file lines, and use syntax-aware function spans (first through last line inclusive), branch counts and control-flow nesting. Publish the counting rules per language with the checker in ENG-02. Include methods and lambdas, ignore lexical braces and comments for control metrics, and exclude generated or vendored paths only through an explicit inventory. Review values above the preferred limits. Above a ceiling, record the metric and location, reason, owner, reviewer, expiry and removal task before a temporary exception is allowed. Keep existing violations in a decreasing baseline, reject new or increased violations by default, require reviewer approval for any temporary exception, and retire every unresolved violation and exception by release. Extract cohesive behavior along the ownership boundaries. Arbitrary file splits and hiding complexity in helpers fail review.

Use braces where the language supports or requires them, and native block delimiters for other languages. Blank-line separate adjacent functions and follow a completed control block with a blank line before the next statement. Attach continuation clauses. Follow the [language-specific formatting rules](native-development.md#formatting). Add Natvis for complex native objects with compact, bounded summaries and safe handling of absent fields and invalid or empty states. Never expose credentials or sensitive payloads in debugger summaries. Verify the summary and expansion in Visual Studio.

Follow the [Phase F naming, directory and include conventions](naming-and-includes.md) when adding or moving files. The staged inventory records how the conventions apply to the QA-03 tree.

Use one shared C++20 `dh::Result<T>` and `dh::Result<void>` with typed `dh::Error` and `[[nodiscard]]` result handling. Keep compiler exceptions enabled. Return explicit errors for fallible internal operations, including repository-owned I/O. Translate exceptions from throwing dependencies at the owning boundary into the typed contract. Retain `noexcept` only where the operation guarantees it.

## 5. Test first and retain proof

For a behavior change, record the test and its failing result, the smallest passing implementation and the refactor with passing reruns in the PR. For extraction, record before/after characterization at public seams, including negative and failure paths. Put native tests with their owning MSTest project and cross-system CLI contracts in pytest. Use the latest compatible pytest in development and CI, log the resolved version and keep Python tooling, tests and requirements under `python/`. Keep test fixtures isolated from production composition and release packaging.

The task owner supplies reproducible evidence. Domain owners review their boundaries and approve exceptions. The engineering maintainer owns shared checks and the release maintainer signs off the [scorecard](milestone-7-engineering.md#acceptance-scorecard). Changes to these decisions require a PR that updates the affected matrix, enforcement and acceptance criteria together.
