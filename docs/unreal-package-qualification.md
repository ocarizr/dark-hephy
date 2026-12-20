# Win64 Unreal package inventory qualification

The Launcher inventory qualification uses a Windows x64 host, Win64 Game targets, legacy Pak storage and a clean cook for each case. Development and DebugGame boot checks use NullRHI. Shipping inventory runs omit boot. A pass applies to the exact engine build, distribution, host, target and storage mode. The original qualification fixture and observations remain below the native CLI reproduction.

[Reproduce the current HarborGame native fixture](unreal-fixture-reproduction.md) from checked-in sources and generated maps.

## Build matrix

| Epic Launcher engine | Editor BuildId | Win64 Development legacy Pak result |
| --- | --- | --- |
| 5.3.2 CL 29314046 | 27405482 | **Passed.** MSVC 14.36.32548 and Windows SDK 10.0.26100.0. |
| 5.4.4 CL 35576357 | 33043543 | **Passed.** MSVC 14.38.33145 and Windows SDK 10.0.26100.0. |
| 5.5.4 CL 40574608 | 37670630 | **Passed.** MSVC 14.52.36815 and Windows SDK 10.0.26100.0. Headless boot verification uses NullRHI Shader Model 5. |
| 5.6.1 CL 44394996 | 43139311 | **Passed.** MSVC 14.52.36815 and Windows SDK 10.0.26100.0. |
| 5.7.4 CL 51494982 | 47537391 | **Passed.** MSVC 14.44.35229 and Windows SDK 10.0.26100.0. |
| 5.8.4 CL 58902052 | 55116800 | **Passed.** MSVC 14.50.35739 and Windows SDK 10.0.26100.0. |
| 5.9.0 final CL 61469031 | 61469031 | **Passed.** MSVC 14.50.35739 and Windows SDK 10.0.26100.0. [UE-01 results](#ue-01-launcher-590-final) |

The historical AUD-02 run identified seven installations on D: using Launcher manifests and on-disk metadata. Some Launcher and registry records still pointed to their former C: locations. The engine manifests and on-disk changelists agree for the moved installs. The 5.9 engine manifest, version file and editor log identify CL 60738873, so the Preview 2 evidence applies to that exact build. [Epic's Preview 2 announcement](https://forums.unrealengine.com/t/preview-2-unreal-engine-5-9-preview/2852840/42).


## Build tool prerequisites

| Engine build | Visual Studio 2022 individual component | UBT compiler family to select |
| --- | --- | --- |
| 5.3.2 CL 29314046 | `Microsoft.VisualStudio.Component.VC.14.36.17.6.x86.x64` | `14.36.32532` |
| 5.4.4 CL 35576357 | `Microsoft.VisualStudio.Component.VC.14.38.17.8.x86.x64` | `14.38.33130` |

Install both MSVC v143 x64/x86 components side by side and keep the existing Windows SDK 10.0.26100.0. These are the first preferred families in the installed builds' UBT configuration. Microsoft marks the 14.36 component out of support. [Visual Studio component IDs](https://learn.microsoft.com/en-us/visualstudio/install/workload-component-id-vs-community?view=vs-2022).

When qualifying an additional build, resolve the exact engine identity and check the matching compiler, linker, runtime libraries and SDK before generating fixtures. Pin the compiler and SDK in the disposable project. Run a build-only UBT smoke check for the Win64 Development game target before the first cook, and confirm the selected compiler and SDK in its log. Installation and compiler discovery alone leave runtime qualification pending.

## Configurable Win64 packaging

The 0.2.6 run used Epic Launcher UE 5.8.4 (CL 58902052, editor BuildId 55116800) and a fresh copy of the HarborGame C++ compilation fixture. UBT selected MSVC 14.50.35739 from family 14.50.35717 and Windows SDK 10.0.26100.0. The fixture used its generated maps and native sources. The mixed workflow resolved `HarborGame` for each of the three Game steps and passed the corresponding `-clientconfig` to AutomationTool.

| Step | Win64 Game configuration | Executable under `Windows/HarborGame/Binaries/Win64` | Bytes |
| --- | --- | --- | ---: |
| 1 | Development | `HarborGame.exe` | 219,539,456 |
| 2 | Shipping | `HarborGame-Win64-Shipping.exe` | 100,619,264 |
| 3 | DebugGame | `HarborGame-Win64-DebugGame.exe` | 219,558,912 |

All three AutomationTool invocations returned 0. Each staged executable had the same SHA-256 as its archived counterpart. The run retained `stage`, `archive`, `package-result.json` and AutomationTool logs under each separate step directory. The local evidence root is `D:/b6-qual/final`.

The strict selected-scene Shipping and DebugGame packages both shipped 136 package IDs with no missing or unexpected entries. DebugGame booted `/Game/Maps/Requested` as the first world started for play using the staged configuration-specific executable. Shipping inventory ran without boot. A Shipping boot request with a leading setup step failed in planning with exit 2 and created no run output. The selected cases retained inventory, UAT, Pak and boot evidence where applicable under `D:/b6-qual/ship` and `D:/b6-qual/dbg`.

The DebugGame negative control forced `/Game/Maps/Contamination/Unrelated` to cook. It still verified boot into the requested map, found that single unexpected package and stopped the workflow with exit 1 before the next package. The control's logs and failed inventory are under `D:/b6-bad/fail`.

The legacy Development case verified strict inventory and boot, then published twice to the same receipt under the existing `unreal-win64-development-legacy-pak` identity. Its run output is `D:/b6-qual/legacy` and its store is `D:/b6-qual/qa`.

Deterministic fixtures cover Client and Server target, role, configuration and platform arguments. The audited Launcher matrices lack those roles. UE-02 qualified both named HarborGame roles through ordinary Win64 Development packaging on the official 5.9.0 source checkout. Linux and macOS packaging remain open qualification work. [UE-02 source results](build-qualification.md#ue-59-source-matrix) The [source compilation results](unreal-fixture-reproduction.md#bld-03d-source-compilation) separately cover Harbor and the direct UBT Lyra probe. Scene selection and inventory verification require a qualified Win64 Launcher Game package using legacy Pak.

## Configuration-aware publication

The BLD-07 qualification used the HarborGame native fixture with Epic Launcher UE 5.8.4 (CL 58902052, editor BuildId 55116800). One workflow ran strict selected-scene Development and Shipping packages into the same fresh local directory store at `D:/b7/qa`. Each package was followed by two publish steps. Both Development writes bound to step 1. Both Shipping writes bound to step 4.

| Win64 Game configuration | Target | Package IDs | Missing or unexpected | Staged files | Boot signal | Receipt key |
| --- | --- | ---: | --- | ---: | --- | --- |
| Development | `HarborGame` | 136 | None | 41 | `/Game/Maps/Requested` | `4fe84e136e3f6cbec6aa507a60f14b448d8d3f2532db33032675b6cfa31363ef` |
| Shipping | `HarborGame` | 136 | None | 23 | Omitted | `d2471ef7062e070bd1a8ceba9433d857349602e5f6e2fe6a34b39c64ab846926` |

Each publish pair returned the same receipt path, leaving two schema 2 drops. The manifest keys, staged and committed SHA-256 digests, byte counts and inventory identities agreed. A Shipping boot request and an operator profile without a publish grant both failed before creating run output. See `D:/b7/plan.json`, `run.log`, `verified-publication.json` and the step evidence under `D:/b7/r`. This publication run covers one Launcher build and the local directory provider. The deterministic tests cover DebugGame identity, distinct variants with equal payload bytes, historical Development receipts and failure isolation.

## UE-01 Launcher 5.9.0 final

On December 11, 2026, Dark Hephy 0.3.5 used the retail installation at `D:/EpicGames/UE/UE_5.9/UE_5.9` with CL and editor BuildId 61469031. The checked-in HarborGame C++ fixture ran through format 2 with MSVC 14.50.35739 (family 14.50.35717), Windows SDK 10.0.26100.0 and bundled .NET SDK 10.0.203. Named plan and doctor reported ready, including the strict package and publish bindings. The strict Windows x64 gate matches the installed build metadata, editor commandlet, UnrealEd cooker module, UAT and its scripts, UnrealPak, UBT, .NET host, base configuration and the Cascade startup files by SHA-256. AutomationTool's Windows version resource reads `5.8.0.0` on this install. Its exact hash and installed path identify the qualified payload.

| Win64 Game configuration | Strict package IDs | Staged files | First world | Directory receipt key |
| --- | ---: | ---: | --- | --- |
| Development | 139 | 41 | `/Game/Maps/Requested` | `1b65bfe8b49e74219031bf3670f30befc8226b6afd36b22b999ba5c4f18a51d4` |
| DebugGame | 139 | 27 | `/Game/Maps/Requested` | `9e3c8a7a924f059fc4de988508e3244805fcb711806221f93772d422033339d4` |
| Shipping | 139 | 23 | Boot omitted | `519ef2a2778b3e59a6bffe5c501d564d46b232f4cb7ec5b75ca88469b433aefe` |

All three inventories had zero missing or unexpected packages. The staged Development and DebugGame executables started the selected world first without a map argument and exited 0. Both source defaults pointed to the second map during those runs. With that same alternate default and no boot request, UAT included `/Game/Maps/Second` in Shipping and the strict verifier rejected it. The clean Shipping retry selected the project's default map and ran without a boot request.

One granted local directory store accepted all three identities. Each verified stage published twice to the same respective receipt path. The stage, inventory and archived file SHA-256 digests agreed, and the archived lengths matched the receipt. Injecting `/Game/Maps/Contamination/Unrelated` as an additional cook root gave 140 package IDs and exactly one unexpected package. The Development negative control still booted the requested world, exited the workflow with status 1 before publication, and preserved the store paths and file digests.

The Launcher control rejected Shipping boot, Editor packaging, and Client and Server compilation. An operator profile missing the QA grant also stopped before creating output. The isolated identity controls rejected each mismatched editor, cooker, UAT and UnrealPak payload, Preview 2 metadata, a mismatched editor BuildId and an installation without the installed-build marker. The six earlier Launcher strict builds still passed plan and named doctor. This run covers local directory publication and Win64 Game legacy Pak on the exact retail build. Compact evidence is retained at `D:/ue01/evidence` on the qualification host. [Format 2 reproduction](unreal-fixture-reproduction.md#ue-01-strict-legacy-pak-on-launcher-final)

## Versioned default environment

The Unreal adapter's `engine.default` recipe version 2 accepts the seven exact identities in the build matrix. It matches the Epic Launcher distribution, release version, changelist, and editor BuildId. The supported pair is a Windows x64 host and a Win64 target. An unknown identity or another host or target produces a diagnostic. Named doctor identifies the installation from the recorded Build.version, InstalledBuild.txt and UnrealEditor.modules fingerprints.

The `tool msvc` pin is the x64 toolset family selected in the AUD-02 fixture's UBT configuration and verified against the toolset directory in the UAT log. It covers the compiler, linker and static CRT libraries. The `sdk windows_sdk` pin is `10.0.26100.0` for all seven builds. Fixture preflight checks headers, Windows and UCRT libraries, and the resource compiler. These exact pins reproduce tested selections. The 5.9.0 final pin uses the first preferred MSVC family in its Windows SDK configuration. The local compiler reports 19.50.35739 from that family. Its Windows SDK config specifies 10.0.26100.0 and its bundled .NET SDK directory is 10.0.203. The [Milestone 3 ordinary Shipping run](build-qualification.md) exercised UBT and UAT on that final release. The build matrix above lists the compiler versions reported by UBT, which can differ from the family directory. Dark Hephy's own MSBuild v145 toolset is independent of these pins.

| Unreal build | UBT MSVC family pin | Bundled .NET SDK directory pin |
| --- | --- | --- |
| 5.3.2 | `14.36.32532` | `6.0.302` |
| 5.4.4 | `14.38.33130` | `6.0.302` |
| 5.5.4 | `14.52.36815` | `8.0.300` |
| 5.6.1 | `14.52.36815` | `8.0.300` |
| 5.7.4 | `14.44.35207` | `8.0.412` |
| 5.8.4 | `14.50.35717` | Bundle required, exact version unrecorded |
| 5.9.0 final | `14.50.35717` | `10.0.203` |

The recipe probes check the installed editor, AutomationTool, bundled .NET and UnrealPak at the selected root. Environment fingerprints cover Build.version, InstalledBuild.txt and UnrealEditor.modules. The strict gate also checks tool and configuration payloads. The 5.9.0 final gate includes UBT, the bundled .NET host and the Cascade files that initialize the startup cooker. [Recipe probes](../python/tests/unreal_qualification_checks/unreal_launcher_builds.py)

Asset validation and automation tests resolve the editor, AutomationTool and bundled .NET host used in the adapter's launch preflight. Builds also resolve MSVC, the Windows SDK and the SDK payload in the bundled .NET installation. Packaging adds UnrealPak to the build requirements. An empty capability set contributes no built-in requirements. Custom declarations that extend `engine.default` inherit the requirements for that capability set. Additional pins compose with inherited requirements, and disjoint constraints report both declaring recipes. A custom declaration without a parent contributes only its own requirements.

Named doctor and workflow planning use the same recipe for read-only inspection. Planning reports dependencies only for the selected workflow's capabilities and can still preview a legacy workflow offline. The CLI checks declarations offline. Custom environments and explicit `setup` verify selected requirements before engine steps. Setup may prepare authorized custom dependencies on these Launcher workers. A selected Win64 source checkout has its own [pipeline setup path](workflows.md#prepare-a-win64-unreal-source-checkout). [Build environment qualification](environment-qualification.md) Doctor reads engine binary version resources when available and verifies that exactly one bundled .NET executable is present. For build and package steps, it observes the SDK version from the bundle's SDK directory. It reads x64 MSVC toolset directories under the active Visual Studio installation and standard Program Files roots, and the Windows SDK root registered under Windows Kits. To inspect a nonstandard worker layout, set DARKHEPHY_MSVC_ROOT to the directory containing the versioned VC/Tools/MSVC families, or DARKHEPHY_WINDOWS_SDK_ROOT to the Windows Kits/10 root. Both overrides require absolute paths.

The result establishes the presence and recorded versions of the observed prerequisites. UBT can choose a different installation based on local configuration. The packaging qualification verifies additional engine fingerprints and package behavior during planning and execution.

## Native CLI

A selected-scene step runs from an invocation-local project copy with fresh cook and staging directories. For a project with native source, the adapter builds the editor target in the copy before collecting source evidence. It passes the selected `/Game` long package names to UAT, passes the [requested container selection](workflows.md#package-an-unreal-target) to UAT, and passes `-SkipCookingEditorContent` explicitly. The 5.8.4 UAT log showed that the original fixture's project setting alone omitted the cooker flag. With the explicit flag, the cooker rejected the two example editor packages below. If a boot scene is supplied, the adapter changes `GameDefaultMap` in the copy and launches the staged executable with a fresh user directory and no map argument. The first world started for play must match the requested map. On UE 5.5.4 CL 40574608, the launch also passes `-sm5`. The default NullRHI Shader Model 6 launch reached the map and logged shutdown, then crashed during Nanite resource cleanup in `GPUMessage::FSocket::Reset`. The crash reporter held the process open. The Shader Model 5 launch verifies the same initial world and requires a zero process exit.

Before UAT runs, `-CookList -DumpAssetRegistry` records the project's uncooked hard and soft package edges. The verifier requires the complete transitive closure of the selected scenes, excluding native `/Script` packages. A separate `-CookList -CookShowInstigators` run on an empty project supplies optional engine-owned startup roots and their hard and soft dependency chains. Root reasons include native startup loads, startup soft object paths, and named default-map settings. `/Engine/Maps/Entry` is the installed `BaseEngine.ini` server default. The engine-only probe admits specific engine packages before any Pak inspection. In UE 5.3 through 5.7, `-DPCVars=cook.displaymode=4` enables instigator logging. These builds write dependency reasons as `HardDependency: /Parent` or `SoftDependency: /Parent`. The newer cookers emit the parent before the dependency type. Both formats supply the same package-edge evidence. The inventory recognizes staged project, engine and conventional project or engine plugin mounts. World-partition generated assets, loose package files, unsupported container variants and unreadable dependencies or listings can cause verification to fail.

From an Unreal project using the [Harbor QA workflow](workflows.md#publish-a-verified-qa-package), set `$engineRoot` to a qualified installation directory containing `Engine/Build/Build.version`.

```powershell
$env:DARKHEPHY_ENGINE_ROOT = (Resolve-Path $engineRoot).Path
darkhephy plan qa_drop --json
darkhephy run qa_drop --out out/scene-check
```

The Win64 Launcher capability check requires the fingerprints of the qualified build identity, editor, cooker module, AutomationTool, UnrealPak and base configuration. It checks files relative to the supplied engine root, so moving an installation preserves its identity. A report identifies the matched installation. The UE 5.9.0 source path checks the [source recipe identity](unreal-source-prerequisites.md) and uses the same source tool lifecycle as ordinary packaging. A bare package still uses the normal project-default path.

For UE 5.9.0 on Win64, IoStore verification enumerates each staged TOC and its UCAS partitions. Matching UnrealPak builds list the actual chunks from each TOC and validate reads against the chunk hashes. The package inventory uses export bundle entries with asset or map filenames. The global script metadata and non-package chunks are checked as container evidence, while companion Pak contents are listed independently. The complete staged tree, including metadata and payload partitions, supplies the file digests for strict ZIP or directory publication. The IoStore verifier requires locally installed, readable payloads and rejects encrypted, signed or on-demand TOCs.

On 5.9.0 final the empty startup project enables Cascade so the cooker can initialize its renderer settings. Startup evidence still comes from the selected installation's instigator log, with only `/Engine` package IDs admitted from that probe.

UE 5.3.2 and 5.4.4 ship UnrealPak builds that report the mount point at Log verbosity. The adapter captures the full output and requires the mount record and matching entry count before interpreting package paths. These engines also bundle .NET under the legacy Windows runtime directory.

The package step's `inventory.json` lists the normalized expected package IDs, their evidence and required status, the observed archive entry and listing for each package, and a SHA-256 for each staged file. File paths are relative to the adjacent `stage` directory. The report records the requested container and the observed staging mode. It also records whether the explicit boot request verified, any missing or unexpected package IDs, and evidence errors. The step retains the source registry pages, engine startup list, UAT, Pak and boot logs, and the invocation arguments and exit statuses. Strict discrepancies leave the stage and report available for inspection.

### Opt-in CLI reproduction

The historical Dark Hephy CLI runs used format 1 definitions. The current tests generate format 2 definitions. For Launcher 5.9.0 final, use the [UE-01 HarborGame reproduction](unreal-fixture-reproduction.md#ue-01-strict-legacy-pak-on-launcher-final). The original direct Unreal fixture is documented below.

Build the native executable and install the Python test dependencies. Set `DARKHEPHY_QUALIFY_UE53`, `DARKHEPHY_QUALIFY_UE54`, `DARKHEPHY_QUALIFY_UE55`, `DARKHEPHY_QUALIFY_UE56`, `DARKHEPHY_QUALIFY_UE57` and `DARKHEPHY_QUALIFY_UE58` to the installed roots you want to exercise. Check the actual `Build.version` and editor module manifest if a Launcher record points to a former location. Use an existing, short output root so UAT has room for generated subdirectories. Before fixture generation the qualification test verifies the build-specific MSVC x64 compiler, linker, runtime libraries and Windows SDK. It pins those versions in the disposable fixture and verifies the versions UBT actually selected in each UAT log. For 5.3 or 5.4, provision the preferred MSVC family listed in that engine's UBT SDK configuration before attempting a new qualification.

```powershell
$env:DARKHEPHY_BINARY = (Resolve-Path out/windows-x64/Release/darkhephy.exe).Path
$env:DARKHEPHY_QUALIFICATION_OUT = (Resolve-Path out).Path
python -m pytest -s python/tests/unreal_qualification_checks/test_unreal_scene_cli.py -k local
```

Each requested build generates its own assets with the original fixture generator, a renamed project and logical aliases. The 5.5–5.7 fixture runs the script as an editor commandlet because those builds crashed in the interactive editor under NullRHI. The test checks the changelist, installed distribution marker, editor module BuildId and generating editor's version log. The source project defaults to the second map. Both source scenes independently reference the same material. The test checks boot of the requested map, compares the CLI's required package closure with the fixture's uncooked graph, and verifies that both clean cooks ship identical package IDs. The non-strict case checks selection and boot independently with both fixture scenes. The local publication control publishes the verified stage twice to the same content-keyed drop and verifies the receipt, staged SHA-256 digests and file sizes. The contaminated run must boot the requested map, reject exactly the unrelated map, and leave the QA store byte-for-byte unchanged.

### Native CLI observations

| 5.8.4 control | Observed package IDs | Missing | Unexpected | Boot |
| --- | ---: | ---: | --- | --- |
| Strict clean | 136 | 0 | None | Requested |
| Strict clean repeat | 136 | 0 | None | Requested |
| Non-strict with both scenes | 137 | 0 | None | Requested |
| Strict with injected cook root | 137 | 0 | `/game/maps/contamination/unrelated` | Requested |

The clean runs staged 41 files each. The package IDs matched. Three Win64 manifests, the game executable, its PDB and the Pak had different SHA-256 digests. In one clean pair, the Pak changed from `7294abf7656dfc9a4e18945d0b0995c4f7971c1711b3c33d918b4e6c02d155cc` to `dcd0e31730e664eaba52efc2e76f7f6f68c395bfc674b984dee1087bebccea1a`. The qualification test records the affected paths and both hashes in `repeat-differences.json`. Package verification and byte reproducibility are independent observations.

At the start of AUD-02 the native CLI rejected 5.9 Preview 2 during capability planning. With the Cascade startup probe enabled for that fingerprint, the 5.9 Preview 2 native CLI observed the following results.

| 5.9 Preview 2 control | Observed package IDs | Missing | Unexpected | Boot |
| --- | ---: | ---: | --- | --- |
| Strict clean | 139 | 0 | None | Requested |
| Strict clean repeat | 139 | 0 | None | Requested |
| Non-strict with both scenes | 140 | 0 | None | Requested |
| Strict with injected cook root | 140 | 0 | `/game/maps/contamination/unrelated` | Requested |

For both builds, the two clean runs agreed on the package IDs and staged 41 files each. In each pair, six files had different SHA-256 digests. They were the three Win64 manifests, the game executable, the PDB and the Pak. Both builds replayed local publication to one content-keyed drop and preserved that drop after the strict rejection. The CLI also rejected both combinations of one build's installed identity with the other build's tools before creating an output directory.

The December 9 AUD-02 evidence is under `D:/Projects/dark-hephy/out/aud02` on the qualification host. The `n584/cli-a6_hro9x` and `n59p2/cli-42o8i0b6` directories contain the 0.1.12 run receipts, editor version and BuildId, source and startup evidence, UAT toolchain logs, Pak listings, game command lines, inventories, `repeat-differences.json` and local QA receipts. See `engine-discovery.txt` for the installation recheck and `mixed-build-checks.json` for the mismatched-tool controls.

### Historical relocated install results

| Relocated build | Clean package IDs | Injected-map package IDs | Clean staged files | Changed digests | Evidence directory |
| --- | ---: | ---: | ---: | ---: | --- |
| 5.3 | 3197 | 3198 | 26 | 6 | `older3/cli-2i2jqmt1` |
| 5.4 | 124 | 125 | 37 | 6 | `older4/cli-fbzhnryt` |
| 5.5 | 134 | 135 | 38 | 6 | `ue55-final/cli-gveyjsql` |
| 5.6 | 132 | 133 | 40 | 6 | `u6/cli-bq2ofg47` |
| 5.7 | 134 | 135 | 40 | 6 | `u7/cli-ob63rmta` |
| 5.8 | 136 | 137 | 41 | 6 | `current/cli-adug8q4d` |
| 5.9 Preview 2 | 139 | 140 | 41 | 6 | `current/cli-hjwyd9rk` |

Every qualified build matched its two clean inventories, booted without a map override, and published twice to one local QA drop. The unrelated map was the sole unexpected package in the contaminated case, which failed strict verification and left the QA store unchanged. Raw evidence for all seven attempts is under `D:/Projects/dark-hephy/out/aud02-relocated`. `launcher-installs.json` records the relocated installations. The `u3` and `u4` logs record the original compiler failures, the `compat3` and `compat4` logs record the MSVC 14.42 retries, and `u5` plus `boot5-*` record the original Shader Model 6 boot failure and the direct Shader Model 5 replays. The native stack is in `boot5-dbghelp/threads.log`. `mixed-engine-controls.json` records the rejected mixed-build configurations.

## Historical original fixture reproduction

The Preview 2 run used CL and BuildId 60738873. Its results apply to that build, which current recipes and strict packaging probes have retired.

Use PowerShell at the repository root with Python 3.12+, the pinned engine's Win64 components, and a Visual Studio C++ toolchain and Windows SDK recognized by that build's UBT. Install the exact build through an authorized Epic distribution or obtain a licensed, already provisioned builder for that build. For a source distribution, record the source revision and distribution separately. Verify the root against `Engine/Build/Build.version`, `Engine/Binaries/Win64/UnrealEditor.modules`, and the executable/tool paths recorded by the run. Some Launcher patches use a compatible module BuildId that differs from the release changelist.

```powershell
python python/qualification/unreal/unreal_package_evidence.py --engine $env:DARKHEPHY_QUALIFY_UE58 --expect-cl 58902052 --output out/ueq-58
```

For an untested row, substitute its engine root, exact CL, and output path. Use a fresh, short output path for each run. Two cases produce separate project, intermediate, and staging directories. UAT may build a temporary native target because the fixture disables default engine plugins. The 5.9 Preview 2 installation supplies the renderer's GPU particle console variables through the Cascade plugin, which the fixture enables when the modular plugin is present.

1. The selected engine's editor creates three playable, project-owned maps with PlayerStarts. `/Game/Maps/Requested` and `/Game/Maps/Second` each have a static mesh using `/Game/Materials/Shared`. `/Game/Maps/Contamination/Unrelated` has no fixture asset dependency. Each engine generates its own assets before cooking.
2. The editor rescans uncooked project and engine content and records on-disk hard and soft package edges in `source-registry.json`. Before UAT runs, the script writes the requested root and its closure in `required.json`, then adds justified engine startup roots and their source dependencies to `expected.json`. Startup origins identify named entries in the installed `BaseEngine.ini` or a native initialization call. Those entries allow specific package IDs and their documented dependency chains. A platform may omit allowed startup content.
3. Both cases pass the same requested map as the UAT cook root and set `GameDefaultMap` in the disposable project. The contaminated case adds `[AlwaysCookMaps]` with `+Map=/Game/Maps/Contamination/Unrelated` in its `Config/DefaultEditor.ini`. In the validated cooker source, this list is collected even when a command-line cook root is present.
4. Run the selected engine's `UnrealPak.exe <archive> -List` for each staged Pak. The utility checks the listing header and declared count, records the archive SHA-256 and entry path, and maps `Fixture/Content` to `/Game` and `Engine/Content` to `/Engine`. Normalized IDs are lowercase without package extensions. Sidecars must have a matching package header in their Pak. Unknown mounts, loose packages, IoStore containers, missing archives, and unreadable or incomplete listings fail visibly. Non-package payloads such as configuration and loose font files are outside the inventory.
5. Launch the staged game binary with no command-line map or connection address. The game log must report `LogWorld: Bringing World /Game/Maps/Requested.Requested up for play`. The launch argument receipt and the game's command-line log are the evidence for default-map startup.
6. Inspect `result.json` and each case's `result.json`. A positive pass requires all required packages and zero unexpected package IDs. The negative control must boot the same map, contain the required packages, and have exactly the forced map as its unexpected package. Any other discrepancy or missing evidence fails the row. An untested row means neither observation was attempted on that exact build.

Retain the raw logs, argument and exit receipts, generated project configuration, source graph, and inventory JSON with the staged artifacts outside Git. The `uat.stdout.log` records UBT's selected SDK and compiler. Replay commands using `*.argv.json` and its working directory. The editor command additionally uses `DARKHEPHY_UE_SOURCE` for the absolute source-graph destination and `DARKHEPHY_UE_BASE_ENGINE` for the installed base configuration. For independently checking the Pak format or map collection on a newly provisioned build, consult that installation's `Engine/Source/Developer/PakFileUtilities/Private/PakFileUtilities.cpp` and `Engine/Source/Editor/UnrealEd/Private/CookOnTheFlyServer.cpp` when available, and confirm the raw Pak listing against both known fixture maps.

## Original paired observations

Both installed builds produced the following project package observations. The two source maps independently reference the shared material in `source-registry.json`. Neither graph branch rooted at the requested map reaches the unrelated map or the second map.

| Normalized package ID | Pak entry | Positive | Contaminated |
| --- | --- | --- | --- |
| `/game/maps/requested` | `Fixture/Content/Maps/Requested.umap` | Present and booted | Present and booted |
| `/game/materials/shared` | `Fixture/Content/Materials/Shared.uasset` | Present | Present |
| `/game/maps/second` | `Fixture/Content/Maps/Second.umap` | Absent | Absent |
| `/game/maps/contamination/unrelated` | `Fixture/Content/Maps/Contamination/Unrelated.umap` | Absent | Present and flagged |

For each build, subtracting the positive inventory from the contaminated inventory yields exactly the unrelated map, and the reverse subtraction is empty. Both cases contain the complete required closure. Both strict comparisons fail because the positive stage includes engine packages beyond the independently justified allowlist. Examples include `/engine/editorlandscaperesources/selectbrushmaterial` and `/engine/vreditor/snapgrid/snapgridmaterial`. A rerun needs an independently justified startup or cooker reason for each additional approved package, or cook settings that exclude it while preserving both controls and boot. The observed Pak is evidence of shipment only.

| Build and case | Pak listing files | Package IDs | Unexpected IDs | Pak SHA-256 |
| --- | ---: | ---: | ---: | --- |
| 5.8.4 positive | 1,915 | 197 | 139 | `c2221cd2296dc85fdb2e770849b436bcf28f6825e68416b49e93b97b95597fc2` |
| 5.8.4 contaminated | 1,917 | 198 | 140 | `3c8fdf4c9a75e7f96a397d349a1bf60e4b8616c3a8e8efa2dc01532710147d76` |
| 5.9 Preview 2 positive | 2,058 | 200 | 142 | `70b48ece1099d332a3b3d088bbd683d91058924e3fc1190ac67893db2f3988ad` |
| 5.9 Preview 2 contaminated | 2,060 | 201 | 143 | `2c1857c0cd53ce35d39b01b363148357e3ae3d7276ce44eb6eb87b111c9a70dd` |

The local run roots were `D:/Projects/dark-hephy/out/q58f` and `D:/Projects/dark-hephy/out/q59f` on the qualification host. Both recorded version lines in `editor.log` that agree with their `Build.version`. Each case enumerated the single `Windows/Fixture/Content/Paks/Fixture-Windows.pak` via the same installation's UnrealPak. The full package lists and raw paths are in `shipped.json` and `pak-0.stdout.log`. The game command line and play signal are in `boot.game.log`, and the SDK and BuildCookRun status are in `uat.stdout.log`. Archive digests identify these particular runs and may differ when the fixture is regenerated.
