# Unreal qualification fixtures

`fixtures/unreal/HarborGame` contains an original native project with one Game, Editor, Client and Server rule each. The runtime and editor modules both depend on the original Harbor Signals plugin. The two small Unreal automation tests exercise that dependency. The content-only packaging baseline still uses its existing generator and stock engine targets.

## Materialize a project

Use a new directory under a short scratch path. Run these commands from the repository root.

```powershell
python python/unreal_qualification_fixture.py materialize <new-directory>
python python/unreal_qualification_fixture.py materialize <another-new-directory> --variant named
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
python -m pytest python/tests/test_unreal_native_qualification.py -k launcher -s -rs
```

Pytest prints the fresh evidence directory. It retains the commands, exit codes, native build reports, target receipts, AutomationTool logs, package inventories, and Unreal automation report. The qualification builds Game and Editor Development, generates the maps, runs the two automation tests and checks strict selected-scene legacy Pak packages. Development and DebugGame include boot verification. Shipping verifies inventory and the staged executable digest. The Launcher controls check that Client and Server builds, Editor packaging, and Shipping boot stop before setup or execution.

The standalone materializer accepts `--engine <engine-root>` to enable Cascade where the selected engine provides it. After building the generated project’s Editor target, use the following command to generate asset files. The evidence directory must be new.

```powershell
python python/unreal_qualification_fixture.py maps <HarborGame.uproject> <engine-root> <new-evidence-directory>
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

Run the deterministic CLI fixture cases with `python -m pytest python/tests/test_cli.py -k "qualification_targets or named_program or program_build or named_packages"`. They exercise exact selection, including the ambiguous native rules, and validate stand-in UBT commands and Program receipts for project-local and engine-local outputs. They also exercise blocked Program distributions and reject a named package whose receipt names a different target. These fixtures do not compile Unreal binaries.

Use the same Win64 Launcher prerequisites above and run `python -m pytest python/tests/test_unreal_native_qualification.py -k named_harbor_target_on_launcher -s -rs` to build and strictly stage `HarborAlternate` Development from the ambiguous fixture. The probe checks the UBT target receipt, the UAT target argument, the strict staged executable digest and a separate ordinary package archive.

## Source engine and external Lyra

Each probe explicitly skips when its required opt-in variables are unset. Both use the same Win64 scratch prerequisite as the Launcher test. The HarborGame source-engine test also uses the built Dark Hephy CLI. Provision all external inputs before enabling a probe.

- Set `DARKHEPHY_QUALIFY_HARBOR_SOURCE` to a compatible source engine with built UBT, registered Win64 support, bundled .NET, source dependencies, the compatible compiler and SDK, and Game, Editor, Client and Server Development build support. Run pytest against `python/tests/test_unreal_native_qualification.py` with `-k source_engine -s -rs`. The test plans and compiles the four HarborGame roles using a custom environment for the operator-provisioned SDK and checks the resulting build reports. Allow time and disk space for engine build products.
- Set `DARKHEPHY_QUALIFY_LYRA_PROJECT` to the descriptor of a clean, separately obtained Lyra project with `LyraEditor.Target.cs` and all required content and source dependencies. Set `DARKHEPHY_QUALIFY_LYRA_ENGINE` to its compatible provisioned engine. Keep the scratch root outside the sample tree. Run pytest against the same file with `-k external_lyra -s -rs`. The test copies the project without generated directories, calls Unreal's own build tooling for `LyraEditor Win64 Development`, and checks the target receipt. This is an external UBT probe.

Source-engine execution, Lyra, Program compilation, real Client and Server builds and packages, and non-Win64 execution remain unverified for BLD-03A. The alternative named rules and the deliberately invalid variants provide discovery evidence.
