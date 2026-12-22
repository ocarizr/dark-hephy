# Engine resources and Unreal Engine 5

An engine resource owns the meaning of a project descriptor, asset identifiers, build roles and test selectors. The core sees typed operations, evidence and products. A core pipeline can move between projects by replacing its engine block when both engines can meet every requested contract.

The adapter and operation tables describe the v1 design. See the [current workflow guide](workflows.md) for shipped Unreal operations.

## Adapter interface

| Call | Input | Result and invariant |
| --- | --- | --- |
| `describe` | Adapter edition and static manifest | Resource schema, operation schemas, capabilities and version range. Safe for offline authoring. |
| `probe` | Resolved project, host profile, target and installed tools | Exact engine identity, supported variants and unmet requirements. Read-only. |
| `lower` | Bound operation, typed predecessor products and probe result | Ordered invocations or provider actions, writable areas, effect class and evidence expected. |
| `collect` | Completed invocation, output directory, logs and expected evidence | Typed receipt, diagnostics, inventory, change set or structured test results. Missing evidence fails. |

Capability IDs cover **variants**, e.g. `package.strict_inventory`, `build.server` and `bake.lighting`. A plugin with only ordinary packaging cannot accept a strict request. A provider can constrain an operation to a renderer, project mode, engine minor or SDK. Planning reports a precise constraint; it cannot silently drop fields. The core owns source control and artifact publication, including after a bake.

APP-01 exposes the four ports in the [engine contracts header](../src/engine_contracts/public/darkhephy/engine_contracts/engine.hpp). Tests and providers can implement individual ports. A probe reports capability eligibility independently of tool completion. Lowering consumes a bound operation and probe evidence, and accepts predecessor products for providers that need them. Collection checks the declared evidence kind after the runner reports completion. Strict inventory is a separate requirement from ordinary package output.

The Unreal adapter lowers Data Validation, Smoke, and legacy packaging to literal argument vectors. Compile, qualified packaging, and selected packaging lower to typed actions. Their native argument construction and multi-invocation evidence checks stay together until ADP-05. Existing CORE-05 bindings and CORE-06 readiness remain authoritative. ADP-04 owns the remaining Unreal discovery, source setup and recipe bridge, including the workflow-facing recipe overloads. APP-03 can use the completed-operation fixtures as a reference for executor handoff. QA-02 can extend the independent partial provider fixture for pipeline conformance. The Unreal adapter verifies the native report and reconciles its results with the log selection count. It supplies a typed passing completion and executed test count to collection. Execution checks the evidence against the current step output before it advances the workflow.

## UE5 task mapping

| User request | UE implementation and evidence | Delivery |
| --- | --- | --- |
| Editor, game or server build | Resolve a unique Target.cs or a supported stock target through UBT. Choose target configuration and platform. Collect target receipts and binaries. Ambiguous/custom targets require a host/project binding. | v1 editor/game. Server on source-built fixture with a declared server target. |
| `validate` | Prepare a usable editor, run Data Validation, collect asset-level results. Include registered project validators. | v1 |
| `unreal.blueprints`, `unreal.map_check` | Compile Blueprint assets or run map checks on explicit logical scenes. Collect failing asset identifiers. | v1 engine-specific |
| `cook` and `package` | Resolve target, map roots, config and isolated staging directory. Invoke UAT BuildCookRun or a supported cook commandlet. Record tool/version, inventory and staged products. | v1 desktop |
| `stage` and `test` | Produce a runnable stage when needed. Run editor smoke tests using the automation framework; packaged and multi-role suites use UAT Gauntlet with a staged build and a provisioned device/role mapping. Aggregate case results and retain native logs. | v1 editor smoke and staged desktop smoke. Multiplayer, performance and device labs follow. |
| `bake` | Select an adapter-supported project lighting mode or navigation build. Acquire renderer/GPU capability if required, operate on a disposable materialization, validate output and generate binary change set. | v1 CPU static lighting on a compatible fixture. Navigation and project-defined AI bakes are follow-on provider work. |
| `unreal.commandlet` | Pass an explicitly provisioned commandlet name and literal argument vector. Host policy declares trusted commandlets and their write effects. | v1 |
| `unreal.redirectors` | Scan redirects. Fix-up uses isolated source, records per-asset success and failures, and exports a reviewable change set. Partial changes remain in review and block automatic submission. | v1 scan. Fix, partial handling and protected submit follow. |
| `unreal.buildgraph` | Delegate an existing named graph/target to UAT; treat that graph as one engine step with declared inputs and outputs. | Follow-on. Horde can already launch Dark Hephy through its own thin BuildGraph graph. |

Engine-specific edition-1 signatures are `unreal.blueprints` with no fields, `unreal.map_check { scenes = ["harbor"] }`, `unreal.commandlet { name = "StudioAudit" args = ["-Summary"] }` and `unreal.redirectors` (scan). An adapter descriptor declares these schemas to both the compiler and VS Code. For a custom test suite the engine binding resolves to a selector. The built-in UE smoke selection uses tests flagged Smoke in the editor. A suite bound to a registered Gauntlet configuration selects its staged runner via the installed engine profile. Reject an unknown suite or empty result. [Epic build operations](https://dev.epicgames.com/documentation/unreal-engine/build-operations-cooking-packaging-deploying-and-running-projects-in-unreal-engine) · [Epic Gauntlet execution](https://dev.epicgames.com/documentation/en-us/unreal-engine/running-gauntlet-tests-in-unreal-engine)

### A package with an explicit map set

For `package { scenes = [@harbor] boot = @harbor strict = true }` resolve the logical map to an engine asset ID. Compute an allowed inventory from requested roots, their necessary dependency closure and enumerated engine/platform startup content. Record the root and reason for each entry. Cook to isolated output using invocation-local project settings. For an explicit boot scene, configure the isolated project and observe which world the staged game starts without a map override. Inspect the staged archive contents against the allowlist. A missing requested root, unrelated map, unexplained extra asset, an inventory the adapter cannot inspect, or a boot map outside the root set fails the step. Name the unexpected entries and their recorded origins. Runtime-only references must belong to an explicit declared dependency in the project. Qualification runs compare the inventories and per-file digests of two clean cooks. A differing digest is reported even when inventories match. [Unreal Win64 package qualification](unreal-package-qualification.md)

### A bake that fails halfway

The provisioner must supply a clean disposable copy including a local developer's relevant uncommitted and untracked inputs when requested. Reject the run before baking if the provider cannot faithfully materialize them. Track the base and before-hash of every changed asset. Generate baked data and rescan the requested scenes. On failure leave source unchanged and retain the failing log. On success produce adds, edits and deletes plus their hashes. Applying the set later must recheck every base hash. A stale base is a conflict and applies nothing. Source submission is a distinct privileged operation.

## Host and target coverage

The Unreal adapter resolves exact target variants through a read-only discovery interface. The [target discovery matrix](unreal-target-discovery.md) records the project and engine evidence, the seven audited Win64 installations and the Client and Server blockers.

See the [current build and package matrix](build-qualification.md) for the exact observed variants, including source compilation and Launcher packaging. The [Win64 Unreal inventory qualification](unreal-package-qualification.md) covers the inventory fixture and rerun procedure.

First certification fixture is one **pinned UE 5.6 patch/build ID** with a small C++ game, editor target, two maps sharing a dependency, an unrelated map, a deliberately broken asset, a static-lighting level and a smoke test. Record the exact patch, source/installed distribution, toolchain and SDKs in the fixture manifest before claiming support. Certify Win64 on Windows first, then Linux on Linux and macOS on macOS. Each cell requires a native CLI run and an engine package smoke test. A newer engine minor must pass the same evidence gate. Editor-only validation can be available on a host that lacks a game target SDK.

Android and iOS require SDK/device or signing profiles. PlayStation, Xbox and Switch require licensed kits, SDKs and a private provider. Each target graduates independently; the public catalog can represent it before a release advertises support. Keep restricted commands and vendor material in licensed studio packages.

## Proving the second engine boundary

A conformance fixture implements validate, test and package with a synthetic engine, distinct paths and outputs. Run the exact same pipeline twice changing only its engine declaration. Verify stable portable step order, diagnostic categories, report shape and artifact types. Expect different execution fingerprints and game binaries. An unsupported strict option must fail before the fixture records any execution. A separate fixture binds `unreal.commandlet` to the synthetic engine and expects an unknown-capability diagnostic.

| Adapter order | Resource binds | First useful proof |
| --- | --- | --- |
| UE5 | `.uproject`, engine build and asset/test names | Preflight, strict desktop package, editor and staged smoke, static light bake |
| Unity | Project directory, editor installation, scene/test aliases | Reuse the portable preflight and package definitions on a Unity fixture |
| Godot | Project descriptor, editor and export presets | Resolve a portable target to a preset and report the exported package |
| CryEngine | Project descriptor, installed toolchain and content roots | Prove validation and packaged products before exposing additional capabilities |

Future adapters have no implied parity. A capability enters their catalog only after its contract fixture passes.
