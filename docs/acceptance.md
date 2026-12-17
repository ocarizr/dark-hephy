# Delivery decisions and v1.0 acceptance

The [Milestone 6 Phase C content qualification](content-qualification-acceptance.md) records the live Win64 policy matrix and publication readback.

The [Milestone 5 provisioning matrix](provisioning-acceptance.md) records the supported source-worker scope, qualification gates and reproduction.

The v1.0 design freezes the language edition, starter workflows, capability boundary and evidence required for a release. The following gates distinguish a design decision from a demonstrated product capability.

## Design challenges resolved

| Challenge | Decision adopted | How to falsify it |
| --- | --- | --- |
| A game with one existing project should be trivial to onboard. | One engine declaration, automatic project discovery, four built-in workflows and local defaults. | Give a new user a provisioned agent and a game with tests. Count minutes, edited files and handwritten glue. |
| Moving to another engine can leak Unreal concepts into every pipeline. | Logical scene/suite bindings live in the engine resource. Per-feature capabilities include semantics such as strict inventory. | Swap only the engine block on a shared test pipeline. Reject a weaker engine before execution. |
| A restricted cook can still include unrelated maps or startup content. | Verify the actual staged inventory against roots, required dependencies and enumerated startup content before publish. | Force an unrelated map via packaging settings and confirm the QA store stays empty. |
| A bake or redirector fix can corrupt a working checkout on interruption. | Materialize disposable writable inputs, export a validated change set, recheck base hashes at application. | Kill the editor halfway through and compare all original files against their initial hashes. |
| A single compiler promise could leave other hosts untested. | MSVC and the solution drive Windows development. MSBuild drives target-native builds on Linux and macOS from shared sources. | Build and run the shipped artifact on each minimum host without a developer toolchain. |
| CI integrations could become five competing workflow engines. | Keep a single CLI invocation, structured events and JUnit. Give scheduling and retention to each host. | Run success, engine failure, and failure before tests in every reference job. Compare plans on equivalent hosts. |
| Monolithic extensions could tie plugins to one C++ compiler. | Versioned process protocol, static descriptors, pinned installation, in-process built-ins. | Upgrade a host minor version, use the previous provider and exercise a crash and a protocol-major mismatch. |
| Aggressive reuse or automated retries could publish stale or duplicate outputs. | Reuse only exact in-run prerequisites. Verify immutable publication and reconcile uncertain outcomes by receipt. | Race two publishers, interrupt after commit and retry. Require one visible verified product. |

## Implementation sequence

| Gate | Buildable increment | Exit evidence |
| --- | --- | --- |
| 1 · Language and planner | Native host targets, edition-1 parser, diagnostics, catalog, fake engine, `check` and `plan` | Common golden corpus on three hosts, matching portable plans for equivalent inputs, capability rejection with zero child launches |
| 2 · Local Unreal path | `init`, `doctor`, engine discovery, process lifecycle, validate, preflight and package on Windows | Engineer onboards a fresh UE fixture, gets a working game and locates a broken asset from the CLI |
| 3 · Products and changes | Strict cook/boot selection, server/stage, editor and staged smoke, CPU light bake, source overlays, verified directory publication, symbol inventory and default DDC | Unrelated content rejected, empty suite rejected, source preserved on cancellation, interrupted publication recovered |
| 4 · Editor and integrations | LSP, VSIX, installable provider SDK, pinned bootstrap, reference jobs and reports | Editor parity and trust fixtures, third-party store tested outside core, passing and failing jobs retained on five CI hosts |
| 5 · Release qualification | Native releases, Linux/macOS UE qualification, documentation and onboarding measurements | Published host/engine/target matrix, repeatability results, installation on clean machines and all release scenarios signed off by maintainers |

Unity starts after the common contracts pass the synthetic adapter and UE gates. Godot follows Unity, then CryEngine. New target SDKs, distributed builders, remote DDC, hosted stores/symbol servers, write-capable SCM automation, custom AI/navigation bakes and advanced Gauntlet/device scheduling have independent acceptance tests before promotion to the supported matrix.

## Usability budget

Measure on preprovisioned workstations and agents. Report download, engine installation, compile/cook and operator effort separately. Give at least three engineers unfamiliar with the project an existing buildable game, its smoke selector, and a documented CI agent. Record median and worst times, edited lines and the exact points where they needed help.

| Task | Release criterion |
| --- | --- |
| First local preflight | Median hands-on setup ≤15 minutes, one `.dh` file, zero project scripts. Every tester finishes within one working day including CI onboarding on provisioned infrastructure. |
| First local development package | One CLI invocation after init, zero additional declarations on a standard game, output directory discoverable from the terminal. |
| Move a workflow to CI | One workflow invocation per wrapper and zero edits to `Build.dh`. Reproducing a failure locally requires no login to the build server. |
| Configure QA and lighting | A project with existing scenes/tests adds only logical resource bindings and a named QA pipeline. An artist can locate bake outputs and the failed scene from the report. |
| Compare setup effort | On the same fixture, have the engineers also use their existing UAT/BuildGraph or CI procedure. Common workflows must take fewer median hands-on minutes and no more project-specific files. Investigate any regression before release. |

Freeze a corpus of ten studio workflows before testing: editor build, game build, dedicated server build, validation preflight, ordinary package, strict QA package, editor smoke, staged smoke, static light bake and verified artifact publication. Require at least nine of ten to be expressible using shipped templates/bindings without custom provider or script code. Each advertised capability must independently pass its correctness gate even if a usability target is missed. Exercise a second game project without changing framework sources.

## Regression and release evidence

- **Language.** Round-trip the example file, fuzz malformed input within resource limits, compare editor/CLI diagnostics, test newer editions and reject invalid resource references. Snapshot built-in recipe expansions.
- **Source.** Use Git, hydrated and missing Git LFS objects, an equivalent Perforce revision, an updated shelf and a dirty developer checkout. Verify identical task ordering and accurate revision/overlay reporting.
- **Engine.** Package only one requested map, include its shared dependency, verify the boot map in a launched build, and fail a forced extra map or unreadable inventory. Run a failing validator, a failing test and a selector that matches nothing.
- **Execution.** Interrupt a cook, a bake and a publisher. Confirm child processes exit, leases release, skipped steps never run, source remains intact and no incomplete product is visible. Exercise a conflicting concurrent run and retention of failure logs.
- **Reproducibility.** Repeat a package from clean checkouts with the same pinned engine, SDK, target and inputs. Compare manifests, inventories and bytes. Document a format-specific nondeterminism with evidence before advertising any byte-stability guarantee.
- **CI.** Qualify Jenkins, Horde, TeamCity, CircleCI and GitLab against recorded host/plugin versions. Capture CLI exit, plan digest, run summary and test evidence. Trigger a failure before tests and verify stale JUnit is never attached.
- **Portability and installation.** Install each signed package offline, verify its signature, try a corrupt bundle and recover to the prior good version. Run native CLI and UE fixture on each promised host. Compare logical plans only for equal targets and inputs.
- **Extensions.** Exercise successful handshake, unknown major, malformed descriptor, crash, timeout, cancellation, duplicate provider ID, receipt replay and redaction of credential material in child output.

The release evidence bundle contains exact build inputs and fixture revisions, host/engine/target matrix, sample plans and redacted runs, artifact hashes, CI job references, usability measurements and known limitations. A failed mandatory gate keeps the associated release candidate open.
