# From checkout to QA

## First package

Put Dark Hephy on PATH and set `DARKHEPHY_ENGINE_ROOT` to your provisioned Unreal installation. From a game checkout with one discoverable Unreal project, run:

```powershell
darkhephy init
darkhephy check
darkhephy doctor
darkhephy run package
```

If discovery finds several projects, select one with `darkhephy init --project Harbor/Harbor.uproject`. An existing definition is preserved. `doctor` resolves the project, editor and UAT paths. Install the compiler and SDK required by your Unreal build on the workstation or worker. `doctor` and `run` accept `--engine UE_ROOT` to override the environment variable.

The built-in `package` builds, cooks and archives a Development game for the host desktop using project settings. The CLI prints the archive path. The built-in `preflight` builds the editor, runs Data Validation and runs the Unreal Smoke filter. Use `run validate` or `run test` for the individual operations. The test step retains the Unreal log and native JSON report.

## Publish a verified QA package

Copy [the Harbor example](../examples/project/Build.dh) into your game checkout as `Build.dh`. Update the project path and map IDs to match your game. The example uses two `/Game` map package names, selects both maps, boots into `harbor`, verifies the package strictly and publishes the verified stage to the `qa` directory store.

Provision an exact Epic Launcher build from the [Unreal qualification matrix](unreal-package-qualification.md#build-matrix), spanning 5.3.2 through 5.9 Preview 2, with its Win64 components and matching toolchain. Selected-scene packaging, explicit boot verification and strict inventory are qualified for Win64 Development legacy Pak. The adapter uses an isolated project copy and forces legacy Pak for this path. Other platforms, configurations, distributions and IoStore are outside this qualification.

For a private local trial, leave `DARKHEPHY_PROFILE` unset and use the sample's relative `artifacts/qa` store. That path resolves beneath the directory containing `Build.dh`. Point the engine variable to the actual installation and run:

```powershell
$env:DARKHEPHY_ENGINE_ROOT = 'D:/EpicGames/UE/UE_5.8/UE_5.8'
darkhephy check
darkhephy doctor
darkhephy plan qa_drop --json
darkhephy run qa_drop
```

For shared delivery, change the store path in `Build.dh` to the operator-approved destination, such as `Q:/Harbor/QA`. The worker's service account must see the mount and have filesystem access to read the game inputs, write Unreal and run scratch data, and create, lock, verify and rename files or directories in the store. Give QA readers read access to completed drops. Keep the destination separate from the Unreal project, the run output and reserved project state.

The operator keeps the profile outside the game checkout and sets `DARKHEPHY_PROFILE` to its absolute file path. The allowed root must be an existing absolute directory. A publication destination must resolve within that root after symlink and reparse-point resolution.

```json
{
  "schema": 1,
  "effects": ["read", "write_scratch", "publish"],
  "stores": { "qa": { "allowedRoot": "Q:/Harbor/QA" } }
}
```

With a profile, `check` and the publishing plan require `publish` and the applicable store bindings. A publishing run also requires `read` and `write_scratch`. A nonpublishing plan or run and `doctor` can proceed without store grants. Configure the Unreal root independently of the publication profile.

The directory provider probes locking and rename behavior on the destination. The [PR #13 mounted observation](providers.md#mounted-observation) used both an Unreal CLI case and a native provider case through one Windows client's SMB drive mapping. The [opt-in tests](providers.md#qualification) also accept an authorized UNC test path. The recorded result covers that destination and client session. Cross-client access, server restart and storage loss remain untested.

## Preview a local workflow

Pass `--file PATH` to `check`, `doctor`, `plan` or `run` to use a definition other than `Build.dh`. The current CLI uses the host target.

| Command | What it does |
| --- | --- |
| `darkhephy check` | Validates the whole definition, scene and publish bindings, and authorization and paths for every declared store. It needs no installed engine or game assets. Paths may require filesystem access. |
| `darkhephy plan NAME` | Resolves the named workflow and its capabilities without executing steps. Bare previews work without Unreal. For selected scenes, planning inspects the engine supplied by `DARKHEPHY_ENGINE_ROOT`. It resolves only stores used by the selected workflow and prints the destination for each publish. |
| `darkhephy run NAME` | Resolves the same workflow, locates the project and engine tools, and executes the steps in order. It stops at the first failure. |

`darkhephy plan NAME --json` prints a single object with `workflow`, `engine_provider`, `host_target` and ordered `steps`. Each step has `operation` and `required_capabilities`. A package step includes `package` when it has options. Its `scenes` array and `boot` object use `name` and `asset_id` strings. Its `strict` field is a boolean. Omitted fields stay absent. Publish steps include a `publish` object with the write effect, directory provider, store name, resolved path and one-based `package_step`. A preview checks the requested capabilities and destination policy. The package inventory and store commit are verified during execution.

## Inspect results and retry

Runs write under `.darkhephy/runs/<run-id>/` or to a fresh directory selected with `--out PATH`. In the sample, inspect `step-1/inventory.json` under that run directory. Its `stage` points to the staged tree. Compare the expected and observed package lists and inspect `missing`, `unexpected` and `errors` for discrepancies. Inspect the boot result and retained logs alongside the inventory. Strict verification failures stop publication and retain the available evidence. The qualification harness writes a separate `repeat-differences.json` when comparing file hashes across independent cooks. With non-strict scene selection, extra packages are reported, while missing required packages, evidence errors or a failed requested boot still fail the step. [Inventory and retained evidence](unreal-package-qualification.md#native-cli)

After a successful publish, the CLI prints the path to `<store>/<key>/receipt.json`. That receipt indexes the verified payload in the adjacent `files/` directory with file sizes and SHA-256 digests. If publication fails or is interrupted, inspect the diagnostic and completed receipt before retrying. After fixing the problem, run the workflow with a fresh output directory. The CLI cooks again. The provider verifies and reuses an existing drop for the same manifest, reclaims abandoned private staging under the store lock and fails on a conflicting drop. A new cook can change file digests and produce a different key. [Directory store behavior](providers.md#directory-qa-drops)

The [v1.0 design](README.md) describes planned workflows and integrations, including lighting bakes, source change sets and CI reporting. The [CI guide](ci.md) identifies the assumptions in the reference job samples.
