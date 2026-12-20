# Unreal qualification fixtures

The CLI qualification tests write format 2 build definitions into their disposable workspaces. The linked qualification matrices record the edition used for their original runs.

`fixtures/unreal/HarborGame` contains an original native project with one Game, Editor, Client and Server rule each. The runtime and editor modules both depend on the original Harbor Signals plugin. The two small Unreal automation tests exercise that dependency. The content-only packaging baseline still uses its existing generator and stock engine targets.

## Materialize a project

The [Milestone 6 Phase C content qualification](content-qualification-acceptance.md) gives the policy harness invocation and live acceptance results for HarborGame.

Use a new directory under a short scratch path. Run these commands from the repository root.

```powershell
python python/qualification/unreal/unreal_qualification_fixture.py materialize <new-directory>
python python/qualification/unreal/unreal_qualification_fixture.py materialize <another-new-directory> --variant named
python -m pytest python -k "qualification_fixture or qualification_targets"
```

Set `DARKHEPHY_BINARY` to the freshly built CLI before running pytest. Construction and target discovery tests use synthetic engine metadata and need no Unreal installation. Outputs from earlier qualification runs are unnecessary.

| Variant | Project evidence | Expected discovery or validation |
| --- | --- | --- |
| `native` | `HarborGame`, `HarborGameEditor`, `HarborGameClient`, `HarborGameServer` | One target per role on a compatible source-engine metadata fixture |
| `content` | `Fixture.uproject` with no native rules | Stock engine targets for the existing content-only baseline |
| `named` | `Marina` and `Breakwater` in place of the default Game and Client names | DH discovers the declared roles with the alternate names |
| `missing` | No Server rule | Unsupported Server |
| `ambiguous` | A second Game rule, `HarborAlternate` | Ambiguous automatic Game selection. Exact named Game requests qualify individually. |
| `invalid` | Server filename and rule class disagree | Unknown Server |
| `program` | Separate `HarborTool.uproject`, Program rule and launch module | Compile-only eligibility on a compatible source-built metadata fixture. Installed builds and packaging are blocked. |

## Win64 Launcher execution

Use a provisioned Epic Launcher UE 5.8.4, CL 58902052 with editor BuildId 55116800, MSVC family 14.50.35717, and Windows SDK 10.0.26100.0. Follow the [native build instructions](native-development.md) for Dark Hephy and set the variables to absolute paths on the test host. Leave sufficient disk space for three staged packages and their disposable cook projects.

```powershell
$env:DARKHEPHY_BINARY = '<Release darkhephy.exe>'
$env:DARKHEPHY_QUALIFICATION_OUT = '<existing short disposable directory>'
$env:DARKHEPHY_QUALIFY_HARBOR_LAUNCHER = '<Launcher engine root>'
python -m pytest python/tests/unreal_qualification_checks/test_unreal_launcher.py -k launcher -s -rs
```

Pytest prints the fresh evidence directory. It retains the commands, exit codes, native build reports, target receipts, AutomationTool logs, package inventories, and Unreal automation report. The qualification builds Game and Editor Development, generates the maps, runs the two automation tests and checks strict selected-scene legacy Pak packages. Development and DebugGame include boot verification. Shipping verifies inventory and the staged executable digest. The Launcher controls check that Client and Server builds, Editor packaging, and Shipping boot stop before setup or execution.

The standalone materializer accepts `--engine <engine-root>` to enable Cascade and Editor-only SequencerScripting where the selected engine provides them. After building the generated project’s Editor target, use the following command to generate asset files. The evidence directory must be new.

```powershell
python python/qualification/unreal/unreal_qualification_fixture.py maps <HarborGame.uproject> <engine-root> <new-evidence-directory>
```

The existing Unreal Python recipe creates `/Game/Maps/Requested`, `/Game/Maps/Second`, `/Game/Maps/Contamination/Unrelated`, and the shared material referenced by the first two maps. It regenerates the same asset paths and dependency relationships from a fresh project. Unreal serializes the assets locally.

### BLD-03A results

The checked-in fixture built Game and Editor Development with MSVC 14.50.35739 and Windows SDK 10.0.26100.0. The Editor build produced both HarborGame module DLLs and the Harbor Signals plugin DLL. Both Unreal automation tests passed.

| Win64 Game configuration | Executable under `stage/Windows/HarborGame/Binaries/Win64` | Strict inventory | Boot |
| --- | --- | --- | --- |
| Development | `HarborGame.exe` | 136 package IDs, zero discrepancies | `/Game/Maps/Requested` |
| DebugGame | `HarborGame-Win64-DebugGame.exe` | 136 package IDs, zero discrepancies | `/Game/Maps/Requested` |
| Shipping | `HarborGame-Win64-Shipping.exe` | 136 package IDs, zero discrepancies | Unrequested |

The Launcher rejected the four unsupported requests before setup. Each source-engine or Lyra probe reported an explicit skip with its opt-in variables unset.

### BLD-03B named targets and Program

Run the deterministic CLI fixture cases with `python -m pytest python/tests/cli/test_cli_target_discovery.py python/tests/cli/test_cli_unreal_build.py python/tests/cli/test_cli_unreal_packages.py -k "qualification_targets or named_program or program_build or named_packages"`. They exercise exact selection, including the ambiguous native rules, and validate stand-in UBT commands and Program receipts for project-local and engine-local outputs. They also exercise blocked Program distributions and reject a named package whose receipt names a different target. These fixtures do not compile Unreal binaries.

Use the same Win64 Launcher prerequisites above and run `python -m pytest python/tests/unreal_qualification_checks/test_unreal_launcher.py -k named_harbor_target_on_launcher -s -rs` to build and strictly stage `HarborAlternate` Development from the ambiguous fixture. The probe checks the UBT target receipt, the UAT target argument, the strict staged executable digest and a separate ordinary package archive.

## BLD-08 ordinary Shipping on Launcher final

Use UE 5.9.0 final CL and BuildId 61469031 on a provisioned Windows x64 worker with MSVC family 14.50.35717, Windows SDK 10.0.26100.0 and the bundled .NET SDK. Use the native CLI and a short disposable scratch directory that already exists.

~~~powershell
$env:DARKHEPHY_BINARY = (Resolve-Path out/windows-x64/Release/darkhephy.exe).Path
$env:DARKHEPHY_QUALIFY_UE59 = 'D:/EpicGames/UE/UE_5.9/UE_5.9'
$env:DARKHEPHY_QUALIFICATION_OUT = 'C:/BuildScratch'
python -m pytest python/tests/unreal_qualification_checks/test_unreal_launcher.py -k harbor_shipping_on_launcher_final -s -rs
~~~

The probe builds HarborGameEditor, generates fixture maps and runs UAT through a named ordinary Shipping package. It checks the selected installation, exact target receipt and matching staged and archived executable digests. [Milestone 3 matrix](build-qualification.md)

## UE-01 strict legacy Pak on Launcher final

Use the same retail UE 5.9.0 final installation and toolchain as in the BLD-08 example. Run the tests serially from a native Release build and set the scratch root to an existing, short local path with space for four disposable cook workspaces, their stages, and the three archived QA payloads.

~~~powershell
$env:DARKHEPHY_BINARY = (Resolve-Path out/windows-x64/Release/darkhephy.exe).Path
$env:DARKHEPHY_QUALIFY_UE59 = 'D:/EpicGames/UE/UE_5.9/UE_5.9'
$env:DARKHEPHY_QUALIFICATION_OUT = 'D:/ue01'
python -m pytest python/tests/unreal_qualification_checks/test_unreal_environment_cli.py -k 'environment_through_cli and 5.9.0' -s -rs
python -m pytest python/tests/unreal_qualification_checks/test_unreal_strict_qualification.py -k 'ue59_final' -s -rs
~~~

The format 2 workflow builds HarborGameEditor and generates the maps with the exact Launcher editor. Each strict package selects the requested map and runs from an isolated copy. Development and DebugGame start that world first with no map override while the source project defaults to the second map. For Shipping, the harness sets the source default to the selected map and requests inventory without boot. The two pipelines publish each verified stage twice to one explicitly granted directory store. The harness checks the schema 2 keys, identities, file sizes and SHA-256 digests against the archived copies. The unrelated map control must fail before publication and preserve the store's files and digests.

The companion probe copies the required fingerprints and read-only platform metadata to a scratch mirror. It runs plan against the exact set, then substitutes the editor command, cooker module, AutomationTool and UnrealPak individually. It also tests Preview 2 metadata, a mismatched editor BuildId, and a missing installed-build marker. Plan, doctor and run must reject each changed set before setup or run output.

Keep `engine.json`, `ue01-result.json`, the CLI and tool invocation and exit receipts, the inventories, the target and QA receipts, and the relevant boot and tool log lines before removing generated projects, stages and catalog payloads. [UE-01 results](unreal-package-qualification.md#ue-01-launcher-590-final)

## Selected-scene container inventory on UE 5.9.0

Run the existing Harbor fixture with the Launcher CL 61469031 installation and the prepared source checkout at `3eff67728f3af055923319b71972e86b39cc77bd`, CL 0. Set `DARKHEPHY_QUALIFY_UE59_LAUNCHER_CONTAINERS` and `DARKHEPHY_QUALIFY_UE59_SOURCE_CONTAINERS` to those roots. Set `DARKHEPHY_BINARY` to the Release CLI and `DARKHEPHY_QUALIFICATION_OUT` to an existing disposable scratch directory. The source run requires the engine build intermediates that UBT needs to compile HarborGame and its editor.

```powershell
python -m pytest python/tests/unreal_qualification_checks/test_unreal_container_qualification.py -k selected_container_inventory
```

Each engine runs an explicit Pak override and a project-default IoStore package. The test inspects the verified ZIP and local directory receipt, then injects an unrelated map and checks that strict verification stops export and publication.

## BLD-03D source compilation

Use a provisioned UE 5.9.0 source checkout at official release revision `3eff67728f3af055923319b71972e86b39cc77bd`, CL 0. Run Epic's `Setup.bat` and `GenerateProjectFiles.bat` for that checkout before enabling the probes. Check for its bundled .NET, Win64 registration and built UBT, a supported MSVC x64 toolchain, Windows SDK 10.0.26100.0 and sufficient memory and scratch space. Use the CLI from the [native build](native-development.md). An editor executable and AutomationTool are optional for this compilation exercise. The engine supplies their independent lifecycle observations.

Use a short local scratch path outside the engine and original sample. Run pytest serially and allow the compiler to reuse intermediate files in the checkout. Cold builds can produce many gigabytes of intermediate output. The harness uses a standalone `provisioned` environment and explicitly passes the source root to Dark Hephy. It captures discovery, doctor and plan along with each independent Win64 Development build and checks the source revision, selected target, UBT receipt and PE products.

```powershell
$env:DARKHEPHY_BINARY = (Resolve-Path out/windows-x64/Release/darkhephy.exe).Path
$env:DARKHEPHY_QUALIFICATION_OUT = '<existing short disposable directory>'
$env:DARKHEPHY_QUALIFY_HARBOR_SOURCE = '<source engine root>'
python -m pytest python/tests/unreal_qualification_checks/test_unreal_source_build.py -k source_engine -s -rs
```

The same selection builds the separate `HarborTool` Program fixture. To reproduce one Harbor case, add its target to the `-k` expression. Each target gets an independent pipeline and keeps its own exit status, elapsed seconds and build evidence.

Use a separately obtained, compatible Lyra sample with its source and plugins present. The probe copies the project without generated directories and preserves the original descriptor. It uses the selected source checkout's `Build.bat` with an explicit `-Project` for the direct UBT probe. A separate Dark Hephy probe requests the exact `LyraEditor` target with `--engine`. When discovery cannot determine all target roles, the latter verifies the diagnostic and that execution stops before creating build output.

```powershell
$env:DARKHEPHY_QUALIFY_LYRA_PROJECT = '<external Lyra .uproject>'
$env:DARKHEPHY_QUALIFY_LYRA_ENGINE = $env:DARKHEPHY_QUALIFY_HARBOR_SOURCE
python -m pytest python/tests/unreal_qualification_checks/test_unreal_lyra.py -k external_lyra -s -rs
```

The tests print their evidence directories. Preserve the small command logs, build reports, manifests and receipts before removing the disposable project copies. Keep the engine's reusable build products in place.

### Local HarborGame results

On December 10, 2026, the Win64 host used MSVC 14.50.35739 from toolchain family 14.50.35717, Windows SDK 10.0.26100.0, bundled .NET SDK 10.0.203 and ISPC 1.24.0. The host had 20 CPU cores, 63.71 GiB of RAM and a 67.71 GiB commit limit in UBT. It started with about 1.22 TB free on the build volume. One UBT build ran at a time using UBA's local executor.

The initial discovery reported `source`, `partially_prepared` and the exact source revision above. Doctor found `UE5.sln`, UBT and the bundled .NET host. It showed missing editor commands and AutomationTool. Named `doctor` and `plan` each returned exit 0 with a ready standalone recipe and selected the exact target in every row.

| Exact target | UBT actions | Dark Hephy elapsed | Exit | Verified product |
| --- | ---: | ---: | ---: | --- |
| `HarborGame` | 610 | 9m 57s | 0 | `HarborGame.exe` (218,631,168 bytes) |
| `HarborGameEditor` | 2,098 | 24m 19s | 0 | `UnrealEditor-HarborGame.dll`, `UnrealEditor-HarborGameEditor.dll`, `UnrealEditor-HarborSignals.dll` |
| `HarborGameClient` | 606 | 7m 50s | 0 | `HarborGameClient.exe` (218,543,616 bytes) |
| `HarborGameServer` | 583 | 7m 25s | 0 | `HarborGameServer.exe` (199,696,384 bytes) |

Dark Hephy paired each UBT manifest with a project receipt for Win64 x64 Development at UE 5.9.0 CL 0. The Editor receipt also identified `UnrealEditor.exe` and `UnrealEditor-Cmd.exe` in the source checkout, with editor BuildId `de2c7735-5a39-4643-ab7e-bac6bf461b37`. The immediate post-Editor lifecycle reported `editor_available` and listed AutomationTool as the remaining package-tool blocker. At the time, the built-in `engine.default` recipe required an installed engine identity. Named doctor and plan returned exit 0 for all four roles after the builds. All four incremental rechecks passed with Dark Hephy 0.2.11 on the same project copy in 18.25s total.

### Local HarborTool results

The first source build selected the exact Program target, then UBT exited with `RulesError` in 3.65s (Dark Hephy exit 1). Its linked `Launch` dependency pulled in `ApplicationCore`, which the standalone target disables. The fixture now uses `Launch` for its entry-point headers and links `Core` and `Projects`.

The corrected opt-in Program probe passed with Dark Hephy 0.2.11. UBT ran 34 actions and Dark Hephy exited 0 in 22.45s. The engine-side `HarborTool.target` receipt and project-side `HarborTool.exe` (14,434,816 bytes) verified Program Win64 x64 Development at UE 5.9.0 CL 0.

### Local Lyra results

Epic's `Build.bat` ran `LyraEditor Win64 Development` against a disposable copy with an explicit `-Project`. UBT exited 0 after 24m 20s and 2,714 actions. Its `LyraEditor.target` verified the Editor variant, x64 architecture, UE 5.9.0 CL 0 and the same editor BuildId as HarborGameEditor. The copy produced `UnrealEditor-LyraEditor.dll` (364,544 bytes) and `UnrealEditor-LyraGame.dll` (4,945,920 bytes). UBA requeued two ModelingComponents compilation actions after hitting its commit memory threshold. Both actions completed on retry.

Dark Hephy used the same copy and source root for the exact `LyraEditor` request. Named doctor and plan returned exit 2 both before and after the UBT build. The diagnostic listed the project's `Platforms` directory and its target rules as unresolved evidence. `run` returned exit 2 in 0.22s before creating its output directory. The original `.uproject` retained its `5.9` association and the same SHA-256.

## UE-02 ordinary Client and Server on 5.9.0 source

Use the provisioned Epic source checkout from BLD-03D at revision `3eff67728f3af055923319b71972e86b39cc77bd` with its Development Editor already built. The Windows qualification host used x64 MSVC family 14.50.35717, Windows SDK 10.0.26100.0 and the checkout's bundled .NET SDK. From that checkout, prepare and check the source tools with Epic's batch entry points. Run one native build at a time.

~~~powershell
.\Engine\Build\BatchFiles\RunUAT.bat -List
.\Engine\Build\BatchFiles\Build.bat ShaderCompileWorker Win64 Development -WaitMutex
.\Engine\Build\BatchFiles\Build.bat UnrealPak Win64 Development -WaitMutex
.\Engine\Build\BatchFiles\Build.bat BootstrapPackagedGame Win64 Shipping -WaitMutex
.\Engine\Build\BatchFiles\Build.bat CrashReportClient Win64 Shipping -WaitMutex
.\Engine\Build\BatchFiles\RunUAT.bat Turnkey -command=VerifySdk -platform=Win64
~~~

These commands reproduce the original UE-02 preparation. For a pipeline-managed run, add a leading `setup` to a named package pipeline and select the same source engine. [Source checkout setup](workflows.md#prepare-a-win64-unreal-source-checkout)

Check each exit code. `RunUAT.bat -List` uses the bundled SDK to build and publish AutomationTool when needed. It then initializes AutomationScripts, including BuildCookRun, Win64 support and Turnkey. The native helper builds and the packaging runs reuse intermediate products in the checkout.

From the Dark Hephy repository, use a native Release build and an existing short scratch directory outside the engine and fixture. Run the probe serially.

~~~powershell
$env:DARKHEPHY_BINARY = (Resolve-Path out/windows-x64/Release/darkhephy.exe).Path
$env:DARKHEPHY_QUALIFY_SOURCE_PACKAGE = 'D:/Projects/UnrealEngine'
$env:DARKHEPHY_QUALIFICATION_OUT = 'D:/dh-ue02'
python -m pytest python/tests/unreal_qualification_checks/test_unreal_source_package.py -k 'harbor_packages_on_source_engine or source_package_receipt' -s -rs
~~~

The probe makes a fresh native HarborGame copy, builds its Editor, and generates the fixture maps with the selected editor commandlet. Both format 2 packages use the standalone `provisioned` environment and explicitly select the source engine. Named doctor and plan must admit each exact role and target before either package runs. Each ordinary Win64 Development run verifies BuildCookRun's build, cook, stage and archive completion, checks the project and engine identity in the UAT command and target receipt, and measures the x64 executable independently under the role-specific stage and archive. The receipt controls reject changed roles, names, configurations, architectures, platforms, project or launch paths and engine versions.

Retain the command and exit records, tool fingerprints, named plan and doctor reports, editor build receipt and manifest, UAT logs, target receipts and launch manifests before removing scratch copies. [Source qualification matrix](build-qualification.md#ue-59-source-matrix)

## PROV-05 source lifecycle on a prepared Win64 worker

Use a standard Win64 worker and a short empty scratch root outside the source checkout. The opt-in HarborGame harness builds the Editor twice to check reuse, generates fixture maps, and packages the exact Client and Server Win64 Development variants serially through format 2 pipelines with `setup` and `@engine.default`. It runs the machine-only command for each workflow and expects the existing machine prerequisites to be reused. Use the [operator handoff](unreal-source-prerequisites.md#run-managed-machine-setup) for a fresh disposable worker with an approved layout.

~~~powershell
$env:DARKHEPHY_BINARY = (Resolve-Path out/windows-x64/Release/darkhephy.exe).Path
$env:DARKHEPHY_QUALIFY_SOURCE_LIFECYCLE = 'D:/Projects/UnrealEngine'
$env:DARKHEPHY_QUALIFICATION_OUT = 'D:/dh-prov05'
python -m pytest python/tests/unreal_qualification_checks/test_unreal_source_package.py -k harbor_packages_on_source_engine -s -rs
~~~

Retain the definition and source revision, doctor and plan reports, both phases' exit records, environment reports, the Editor build result and receipt, and each package's UAT log, target receipt and launch manifest. Check the compiler and Windows SDK that UBT reports and compare the stage and archive launch binaries. Delete only the disposable project and stage and archive payloads after collecting evidence. The prepared-host runs qualify reuse. The simulated cold and failure fixtures exercise policy and action sequencing. A new vendor install and post-install UBT selection on a cold worker require separate evidence.


## PROV-09 cold source qualification

On the isolated Windows worker, materialize HarborGame before either identity runs a pipeline. Run the helper from the same Dark Hephy source tree used to build the candidate. The destination must be new and sit next to the CI definition. The engine argument enables available plugins needed by the maps.

~~~powershell
python python/qualification/unreal/unreal_qualification_fixture.py materialize C:/WorkerInputs/Harbor/HarborGame --engine C:/WorkerEngines/UE-5.9.0
~~~

Build `HarborGameEditor` under the standard worker after the administrator phase verifies the cold machine prerequisites. Under that same standard account, generate the maps once with the built Editor. Give the map generator a new evidence directory.

~~~powershell
python python/qualification/unreal/unreal_qualification_fixture.py maps C:/WorkerInputs/Harbor/HarborGame/HarborGame.uproject C:/WorkerEngines/UE-5.9.0 C:/WorkerResults/map-evidence
~~~

Require the map command to exit successfully before starting ordinary Client and Server packaging. Retain the map generator's logs next to the target receipts and package evidence. Use a fresh project copy for a new cold qualification. [CI worker handoff](ci.md#source-build-on-a-disposable-windows-worker) · [Cold-worker acceptance procedure](provisioning-acceptance.md#milestone-6-phase-a)
