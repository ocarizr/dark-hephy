# Win64 Unreal package inventory qualification

The qualification uses a Windows x64 host, Win64 Development, legacy Pak storage, a clean cook for each case and a NullRHI game launch. A pass applies to the exact engine build, distribution, host, target and storage mode. The original qualification fixture and observations remain below the native CLI reproduction.

## Build matrix

| Engine target | Distribution and identity | SDK used | Mode | Strict result and evidence |
| --- | --- | --- | --- | --- |
| 5.5.4 CL 40574608 | Target Epic Launcher patch. The registered path lacks both Build.version and the commandlet editor. | Unobserved | Development Pak planned | **Deferred and disabled.** The installation was incomplete at the AUD-02 recheck. |
| 5.6.1 CL 44394996 | Target Epic Launcher patch. The registered path lacks both Build.version and the commandlet editor. | Unobserved | Development Pak planned | **Deferred and disabled.** The installation was incomplete at the AUD-02 recheck. |
| 5.7.4 CL 51494982 | Epic Launcher, installed build, branch `++UE5+Release-5.7`, editor module BuildId `47537391`. Found at handoff. | Unobserved | Development Pak planned | **Deferred and disabled.** Qualification was outside the handoff scope. |
| 5.8.4 CL 58902052 | Epic Launcher, installed build, branch `++UE5+Release-5.8`, editor module BuildId `55116800`. | Windows SDK 10.0.26100.0, MSVC 14.50.35739 | Development Pak | **Passed through the native CLI.** Both clean controls verified the complete inventory. The contaminated control booted and failed strict verification on the injected map. The original fixture comparison failed. |
| 5.9.0 Preview 2 CL 60738873 | Epic Launcher, installed build, branch `++UE5+Release-5.9`, editor module BuildId `60738873`. | Windows SDK 10.0.26100.0, MSVC 14.50.35739 | Development Pak | **Passed through the native CLI.** Both clean controls verified the complete inventory. The contaminated control booted and failed strict verification on the injected map. The original fixture comparison failed. |

The host inventory on December 8, 2026 came from Epic Launcher engine records in `%ProgramData%/Epic/UnrealEngineLauncher/LauncherInstalled.dat` and matching engine `.item` manifests in `%ProgramData%/Epic/EpicGamesLauncher/Data/Manifests`, alongside `HKLM/SOFTWARE/EpicGames/Unreal Engine` and its 32-bit view, `HKCU/Software/Epic Games/Unreal Engine/Builds`, and the repo's configurable `DARKHEPHY_ENGINE_ROOT`. The first December 9 AUD-02 recheck found directories at the 5.5, 5.6 and 5.7 registry paths without `Build.version` or the commandlet editor. By handoff, those files were present for 5.7.4, along with UnrealPak and AutomationTool. The files were still absent for 5.5 and 5.6. The current-user registered-build key, configured environment and custom-root search supplied no additional complete installs. The operator reported that installation was in progress and deferred those three rows. Launcher records can be stale or refer to plugins. For 5.9, the engine manifest and local `Build.version` both identify CL 60738873, while one Launcher inventory record still advertises CL 60351404. Epic's Preview 2 announcement establishes the channel for CL 60738873. A final 5.9 build needs its own row. [Epic's Preview 2 announcement](https://forums.unrealengine.com/t/preview-2-unreal-engine-5-9-preview/2852840/42), [Epic guidance on installed-build discovery and the 5.5.4 record](https://forums.unrealengine.com/t/engine-association-issue/2651662/2), [5.6.1 release announcement](https://forums.unrealengine.com/t/5-6-1-hotfix-released/2639316), [5.7.4 release announcement](https://forums.unrealengine.com/t/5-7-4-hotfix-released/2705041).

## Native CLI

A selected-scene step runs from an invocation-local project copy with fresh cook and staging directories. For a project with native source, the adapter builds the editor target in the copy before collecting source evidence. It passes the selected `/Game` long package names to UAT, forces legacy Pak with `-skipiostore`, and passes `-SkipCookingEditorContent` explicitly. The 5.8.4 UAT log showed that the original fixture's project setting alone omitted the cooker flag. With the explicit flag, the cooker rejected the two example editor packages below. If a boot scene is supplied, the adapter changes `GameDefaultMap` in the copy and launches the staged executable with a fresh user directory and no map argument. The first world started for play must match the requested map.

Before UAT runs, `-CookList -DumpAssetRegistry` records the project's uncooked hard and soft package edges. The verifier requires the complete transitive closure of the selected scenes, excluding native `/Script` packages. A separate `-CookList -CookShowInstigators` run on an empty project supplies optional engine-owned startup roots and their hard and soft dependency chains. Root reasons include native startup loads, startup soft object paths, and named default-map settings. `/Engine/Maps/Entry` is the installed `BaseEngine.ini` server default. The engine-only probe admits specific engine packages before any Pak inspection. The 5.9 Preview 2 probe enables the installed Cascade plugin. Its renderer settings import the GPU simulation texture-size variables registered by Cascade, and the commandlet exits with errors when those variables are missing. World-partition generated assets, packages under unsupported plugin mounts, IoStore, loose packages and unreadable dependencies or listings can cause verification to fail. This format currently accepts Pak package mounts for `/Game` and `/Engine`.

From an Unreal project with a selected-scene workflow, use the qualified installation.

```powershell
$env:DARKHEPHY_ENGINE_ROOT = 'C:\Program Files\Epic Games\UE_5.8'
darkhephy plan qa_scenes --json
darkhephy run qa_scenes --out out/scene-check
```

The Win64 Launcher capability check requires the fingerprints of the qualified build identity, editor, cooker module, AutomationTool, UnrealPak and base configuration. Absolute paths are supplied locally. The Preview 2 fingerprints also cover the Cascade descriptor and its editor modules. A report identifies the matched installation, including its Preview channel where applicable. A bare package still uses the normal project-default path.

The package step's `inventory.json` lists the normalized expected package IDs, their evidence and required status, the observed archive entry and listing for each package, and a SHA-256 for each staged file. `stage` is the root for the file paths. It also records whether the explicit boot request verified, any missing or unexpected package IDs, and evidence errors. The step retains the source registry pages, engine startup list, UAT, Pak and boot logs, and the invocation arguments and exit statuses. Strict discrepancies leave the stage and report available for inspection.

### Opt-in CLI reproduction

Build the native executable and install the Python test dependencies. Use an existing, short output root so UAT has room for generated subdirectories.

```powershell
$env:DARKHEPHY_BINARY = (Resolve-Path out/windows-x64/Release/darkhephy.exe).Path
$env:DARKHEPHY_QUALIFY_UE58 = 'C:\Program Files\Epic Games\UE_5.8'
$env:DARKHEPHY_QUALIFY_UE59_PREVIEW2 = 'C:\Program Files\Epic Games\UE_5.9'
$env:DARKHEPHY_QUALIFICATION_OUT = (Resolve-Path out).Path
python -m pytest -s python/tests/test_unreal_package_cli.py -k local
```

Each requested build generates its own assets with the original fixture generator, a renamed project and logical aliases. The test checks the changelist, installed distribution marker, editor module BuildId and generating editor's version log. The source project defaults to the second map. Both source scenes independently reference the same material. The test checks boot of the requested map, compares the CLI's required package closure with the fixture's uncooked graph, and verifies that both clean cooks ship identical package IDs. The non-strict case checks selection and boot independently with both fixture scenes. The local publication control publishes the verified stage twice to the same content-keyed drop and verifies the receipt, staged SHA-256 digests and file sizes. The contaminated run must boot the requested map, reject exactly the unrelated map, and leave the QA store byte-for-byte unchanged.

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

## Original fixture reproduction

Use PowerShell at the repository root with Python 3.12+, the pinned engine's Win64 components, and a Visual Studio C++ toolchain and Windows SDK recognized by that build's UBT. Install the exact build through an authorized Epic distribution or obtain a licensed, already provisioned builder for that build. For a source distribution, record the source revision and distribution separately. Verify the root against `Engine/Build/Build.version`, `Engine/Binaries/Win64/UnrealEditor.modules`, and the executable/tool paths recorded by the run. Some Launcher patches use a compatible module BuildId that differs from the release changelist.

```powershell
python python/unreal_package_evidence.py --engine 'C:\Program Files\Epic Games\UE_5.8' --expect-cl 58902052 --output out/ueq-58
python python/unreal_package_evidence.py --engine 'C:\Program Files\Epic Games\UE_5.9' --expect-cl 60738873 --output out/ueq-59-preview2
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
