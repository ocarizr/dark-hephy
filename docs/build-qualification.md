# Milestone 3 build targets and configurations qualification

BLD-08 and the preceding engine runs used format 1 definitions. UE-01 exercised strict packaging and publication on Launcher 5.9.0 final with format 2 definitions. UE-02 used format 2 to qualify ordinary Client and Server packages on the official 5.9.0 source release.

**BLD-08 release candidate 0.3.0 · Windows x64 · December 10, 2026**

BLD-08 qualified standalone Development compilation, native Game DebugGame compilation and packaging, and ordinary Game Shipping on two Launcher releases. It reused earlier runs where the shipped implementation and fixture still matched. UE-01 extends the strict inventory, boot and publication evidence to Launcher 5.9.0 final.

## Launcher matrix

Metadata means the read-only installed platform matrix and receipts qualified the exact variant. On all seven rows, the Win64 x64 matrix admitted Game Development, DebugGame and Shipping for native and stock projects and Editor Development and DebugGame for compilation. It omitted Client and Server. Readiness refers to the named CLI's selected toolchain and prerequisite inspection. Execution cells name the configurations exercised with real tools.

| Epic Launcher UE | CL / Editor BuildId | Metadata and workflow readiness | Standalone Dark Hephy compilation | Ordinary Game package | Strict Game inventory, boot and publication |
| --- | --- | --- | --- | --- | --- |
| 5.3.2 | 29314046 / 27405482 | Pass | — | — | Development inventory and boot passed |
| 5.4.4 | 35576357 / 33043543 | Pass | — | — | Development inventory and boot passed |
| 5.5.4 | 40574608 / 37670630 | Pass | — | — | Development inventory and boot passed with NullRHI SM5 |
| 5.6.1 | 44394996 / 43139311 | Pass | — | — | Development inventory and boot passed |
| 5.7.4 | 51494982 / 47537391 | Pass | — | — | Development inventory and boot passed |
| 5.8.4 | 58902052 / 55116800 | Pass | Game Development and DebugGame, Editor Development, named Game Development | Development, DebugGame, Shipping, named Development | All three inventories passed. Development and DebugGame boot passed. Mixed Development and Shipping local publication passed. |
| 5.9.0 final | 61469031 / 61469031 | Pass for ordinary and strict workflows | Editor Development for the HarborGame fixture | Named Game Shipping passed in BLD-08 | UE-01 verified Development, DebugGame and Shipping inventories and local publication. Development and DebugGame verified first-world boot. |

An em dash marks combinations without separate execution evidence in this matrix. Exact preconditions and historical inventory results are in the [Unreal target discovery](unreal-target-discovery.md), [environment qualification](environment-qualification.md) and [package inventory qualification](unreal-package-qualification.md) guides.

The historical BLD-08 5.9.0 final run used a disposable copy of the checked-in HarborGame C++ fixture. Dark Hephy compiled HarborGameEditor, generated maps with the matching editor commandlet, and ran an ordinary project-default package with explicit target HarborGame and Shipping configuration. UAT returned zero after build, cook, stage and archive. UBT reported MSVC 14.50.35739 from family 14.50.35717 and Windows SDK 10.0.26100.0. The Win64 x64 Game Shipping receipt reported CL and BuildId 61469031. The staged and archived HarborGame-Win64-Shipping.exe matched in size and SHA-256. The opt-in test verifies those outputs alongside named doctor and plan. [Fixture reproduction](unreal-fixture-reproduction.md#bld-08-ordinary-shipping-on-launcher-final)

## UE 5.9.0 source matrix

The checked-out Epic release was revision `3eff67728f3af055923319b71972e86b39cc77bd`, CL 0, with built UBT and a bundled .NET host. Dark Hephy used a standalone custom environment on the provisioned host. The Win64 Development runs produced matching UBT manifests, target receipts and x64 PE products. [BLD-03D source receipts and reproduction](unreal-fixture-reproduction.md#bld-03d-source-compilation)

[Source recipe and fresh-worker baseline](unreal-source-prerequisites.md)

| Project and selected target | Dark Hephy Win64 Development | Other evidence |
| --- | --- | --- |
| HarborGame | Game compiled | Project executable |
| HarborGameEditor | Editor compiled | Runtime, editor and Harbor Signals modules. Editor BuildId `de2c7735-5a39-4643-ab7e-bac6bf461b37`. |
| HarborGameClient | Client compiled | UE-02 ordinary package passed from the clean source checkout under `WindowsClient`. [Cold run](#ue-02-clean-source-checkout) |
| HarborGameServer | Server compiled | UE-02 ordinary package passed from the clean source checkout under `WindowsServer`. [Cold run](#ue-02-clean-source-checkout) |
| HarborTool | Program compiled | Engine-side target receipt and project-side Program executable. |
| LyraEditor | Explicit named build rejected before output creation | Direct Epic Build.bat/UBT build passed with matching Editor receipt and Lyra DLLs. Lyra's `Platforms` and unresolved rules block Dark Hephy discovery. |

In BLD-08, both named package workflows stopped before setup or output because the source checkout lacked AutomationTool. UE-02 used the same checkout after Epic's UAT bootstrap and Win64 helper builds. Named doctor and plan returned exit 0 for both exact roles under the standalone custom `provisioned` environment. Source pipelines with a leading `setup` can instead prepare checkout-local tools with the default environment or a custom environment. [Source checkout setup](workflows.md#prepare-a-win64-unreal-source-checkout)

Both Dark Hephy packages returned exit 0 after AutomationTool completed build, cook, stage and archive. Each run retained a Win64 x64 Development receipt with the expected target name and role, and the binary under `HarborGame/Binaries/Win64` matched independently across stage and archive.

| Package target | Role-specific output | Executable bytes | Stage and archive SHA-256 |
| --- | --- | ---: | --- |
| `HarborGameClient` | `WindowsClient` | 223,313,408 | `721f8460ec30ab17e6416fc027816259008d1aed4aebbd46965880b3e8671fab` |
| `HarborGameServer` | `WindowsServer` | 204,460,032 | `56594f7da1d594edd342c4d8957a97ae2ba9edc6c7fb59f7ad79334490725893` |

UE-02 used the bundled .NET SDK 10.0.203, MSVC 14.50.35739 from family 14.50.35717, and Windows SDK 10.0.26100.0. The engine revision, UAT and UBT invocations, project receipts, staging manifests, elapsed times and binary hashes are retained on the qualification host in `out/retired-evidence/ue02`. [UE-02 reproduction](unreal-fixture-reproduction.md#ue-02-ordinary-client-and-server-on-590-source)

In the pipeline-managed setup replay, named plan and doctor reported an AutomationTool action while `AutomationTool.dll` was held aside. Setup built and initialized it through Epic's `RunUAT.bat -List`. The following Server package completed all UAT phases with matching 204,458,496-byte stage and archive executables. A subsequent plan reported `ready` with an empty setup action list. The separate replay evidence is under `out/retired-evidence/ue02/source-setup-review-live`.

### UE-02 clean source checkout

On December 11, 2026, both named HarborGame pipelines passed ordinary Win64 x64 Development packaging on a fresh linked worktree at revision `3eff67728f3af055923319b71972e86b39cc77bd`, CL 0. The initial Git status and clean preview were empty. The worktree started without the bundled .NET SDK, UBT, AutomationTool, the Editor, ShaderCompileWorker, UnrealPak or the Windows bootstrap executable. The run used a separate copy of Epic's dependency download cache and existing HarborGame fixture maps. The original engine checkout and caches were preserved.

Named plan and doctor reported both pipelines as `preparable` against the clean worktree. The Client pipeline's leading `setup` ran GitDependencies and built the required tools with Epic's checkout-local build scripts. The Development Editor completed 9,644 actions in 2h 49m. **Dark Hephy's setup made `Setup.bat` and `GenerateProjectFiles.bat` unnecessary for this run.** The Server pipeline included its own `setup` step and reused the tools prepared by the Client on the same worktree. Its plan reported `ready` with no pending setup actions.

| Target | Output | Pipeline elapsed | Executable bytes | Matching stage and archive SHA-256 |
| --- | --- | ---: | ---: | --- |
| `HarborGameClient` | `WindowsClient` | 3h 17m 33s | 223,294,464 | `cd7713d8d373cfa7d5ed280e4835c7d575687228cc5a22cba16f5592b8a8467d` |
| `HarborGameServer` | `WindowsServer` | 11m 28s | 204,442,112 | `c25fc41454bb494985455a9cb565e29e5ff93264e7653a238ea14765e1c0aa95` |

Both runs returned exit 0 through UAT build, cook, stage and archive. The qualification verified the named Client and Server receipts and measured the staged and archived executables independently. The cold-start inventory, plans, setup receipts, UAT logs and hashes are retained on the qualification host under `out/retired-evidence/ue02/cold`.

## Delivered code and evidence

| Work item | Delivered contract | Qualification evidence |
| --- | --- | --- |
| BLD-01 · `0d51103` | Typed build role, configuration, platform, architecture and variant identity in `src/build.*` | Native build-domain tests for defaults, constraints and identities. |
| BLD-02 · `e4c0718` | Format 1 build and package fields and offline diagnostics in `src/language/private/language.cpp` and `src/workflow/private/workflow.cpp` | Parser and CLI suites cover valid values, defaults, source locations and invalid fields. |
| BLD-03 · `464fbc6` | Read-only native rules and installed stock targets in `src/unreal/private/unreal_targets.cpp` | Native and content-only capability probe on all seven exact Launcher builds plus deterministic refusal controls. |
| BLD-03A · `429ffce` | Versioned native, content-only, ambiguous, missing, invalid and Program fixtures | Checked-in Harbor materialization, generated maps and 5.8.4 Editor automation cases. |
| BLD-03B · `461f3f4` | Exact named selection, named package launch evidence and Program receipts | HarborAlternate Development compiled, strictly staged and ordinarily archived on 5.8.4. Wrong, conflicting and unresolved names fail in deterministic controls. |
| BLD-03C · `e910a8f` | Source lifecycle and final Launcher identity with independent compile and package prerequisites | The release recognized 5.9.0 final and rejected strict requests on that build. The probe observed the source lifecycle and explicit root. |
| BLD-03D · `816f86d` | Harbor and Lyra opt-in source qualification | Five real Harbor Development roles through Dark Hephy, plus separate direct UBT and Dark Hephy refusal receipts for Lyra. |
| BLD-04 · `4b0479c` | Exact workflow planning and selected environment inspection | Named plan and doctor agree on target, role and readiness. M2-02 worker readiness checks scope dependencies to the chosen workflow and show blocked, preparable and ready transitions with explicit setup. |
| BLD-05 · `41aab40` | UBT standalone runs, manifests and verified receipts in `src/unreal/private/unreal_build.cpp` | HarborGame and HarborGameEditor compiled on 5.8.4. Game DebugGame produced its configuration-specific executable. Repeated Development build verified existing products. The preflight order and compatibility path are covered by CLI tests. |
| BLD-06 · `b156144` | Per-variant ordinary packaging, scoped strict evaluation and unchanged bare Development path | Real Development, DebugGame and Shipping on 5.8.4. DebugGame booted the requested first world. The forced unrelated map rejected the inventory before the next step. Ordinary Shipping passed on 5.9.0 final. |
| BLD-07 · `3f39e23` | Bind verified products to the nearest strict package and key drops by identity and payload | One 5.8.4 store accepted distinct Development and Shipping identities. Two publishes per configuration replayed to the same respective receipt. The legacy Development key/replay control and deterministic historical receipt coverage passed. |

Named Launcher controls reject Client and Server, Editor package and Shipping boot with exit 2 before run or binary output. Deterministic tests also cover incompatible platforms, Program packaging, wrong receipts, ordered failure, invalid environment grants, and publication integrity. Explicit package outputs stay in per-step stage and archive directories. The verified store identity includes engine, build fingerprint, role, configuration, target, platform and architecture, plus the hashed file evidence in its receipt. Ordinary package reports carry the variant and command, with exact installation identity in named plan/doctor and the engine's target receipt. [Publication controls](unreal-package-qualification.md#configuration-aware-publication)

[UE-01 retail strict results and controls](unreal-package-qualification.md#ue-01-launcher-590-final) · [Format 2 reproduction](unreal-fixture-reproduction.md#ue-01-strict-legacy-pak-on-launcher-final)

## Follow-ups and boundaries

1. **Lyra discovery.** Qualify read-only evidence for UE platform extensions and target rules that require evaluation. Preserve the existing fail-closed behavior until exact-role and ambiguity controls pass. Retest Dark Hephy on a disposable Lyra copy.
2. **Other combinations.** Open qualification work includes Linux and macOS Unreal execution and other source role and configuration combinations. UE-02 covers ordinary Win64 Development packaging. Strict source inventory, runtime boot and QA publication have separate qualification requirements. The local checks cover the shared CI CLI contracts on Windows. Agent setup and report retention on individual CI services need their own runs.

Compact BLD-08 receipts are retained locally in `out/bld08-evidence`. Reproduction commands and earlier evidence locations are linked in the relevant rows above.
