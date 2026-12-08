# Win64 Unreal package inventory qualification

This fixture measures package contents and startup for milestone task 5. The experiment uses Win64 Development, legacy Pak storage, a clean cook for each case, and a NullRHI game launch. A pass applies to the exact build, distribution, target, and storage mode in the matrix.

## Build matrix

| Engine target | Distribution and identity | SDK used | Mode | Strict result and evidence |
| --- | --- | --- | --- | --- |
| 5.5.4 CL 40574608 | Target Epic Launcher patch. The registered default path is absent. | Unobserved | Development Pak planned | **Untested.** Provision the exact Win64 build and run the procedure below into `out/ueq-55`. |
| 5.6.1 CL 44394996 | Target Epic Launcher patch. The registered default path is absent. | Unobserved | Development Pak planned | **Untested.** Provision the exact Win64 build and run into `out/ueq-56`. |
| 5.7.4 CL 51494982 | Target Epic Launcher patch. The registered default directory lacks `Engine/Build/Build.version`. | Unobserved | Development Pak planned | **Untested.** Repair or provision the exact Win64 build and run into `out/ueq-57`. |
| 5.8.4 CL 58902052 | Epic Launcher, installed build, branch `++UE5+Release-5.8`, editor module BuildId `55116800`. | Windows SDK 10.0.26100.0, MSVC 14.50.35739 | Development Pak | **Failed.** See the paired observations below. |
| 5.9.0 Preview 2 CL 60738873 | Epic Launcher, installed build, branch `++UE5+Release-5.9`, editor module BuildId `60738873`. | Windows SDK 10.0.26100.0, MSVC 14.50.35739 | Development Pak | **Failed.** See the paired observations below. |

The host inventory on December 8, 2026 came from Epic Launcher engine records in `%ProgramData%/Epic/UnrealEngineLauncher/LauncherInstalled.dat` and matching engine `.item` manifests in `%ProgramData%/Epic/EpicGamesLauncher/Data/Manifests`, alongside `HKLM/SOFTWARE/EpicGames/Unreal Engine` and its 32-bit view, `HKCU/Software/Epic Games/Unreal Engine/Builds`, and the repo's configurable `DARKHEPHY_ENGINE_ROOT`. The current-user registered-build key and environment override supplied no additional installs on this host. Launcher records can be stale or refer to plugins. For 5.9, the engine manifest and local `Build.version` both identify CL 60738873, while one Launcher inventory record still advertises CL 60351404. Epic's Preview 2 announcement establishes the channel for CL 60738873. A final 5.9 build needs its own row. [Epic's Preview 2 announcement](https://forums.unrealengine.com/t/preview-2-unreal-engine-5-9-preview/2852840/42), [Epic guidance on installed-build discovery and the 5.5.4 record](https://forums.unrealengine.com/t/engine-association-issue/2651662/2), [5.6.1 release announcement](https://forums.unrealengine.com/t/5-6-1-hotfix-released/2639316), [5.7.4 release announcement](https://forums.unrealengine.com/t/5-7-4-hotfix-released/2705041).

## Reproduce on a provisioned machine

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

## Paired observations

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
