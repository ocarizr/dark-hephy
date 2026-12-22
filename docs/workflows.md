# From checkout to QA

## First package

Put Dark Hephy on PATH and set `DARKHEPHY_ENGINE_ROOT` to your provisioned Unreal installation. From a game checkout with one discoverable Unreal project, run:

```powershell
darkhephy init
darkhephy check
darkhephy doctor
darkhephy run package
```

If discovery finds several projects, select one with `darkhephy init --project Harbor/Harbor.uproject`. Init creates a minimal format 2 definition and preserves an existing definition. `doctor` resolves the project, editor and UAT paths. Install the compiler and SDK required by your Unreal build on the workstation or worker. `doctor` and `run` accept `--engine UE_ROOT` to override the environment variable. The examples below use format 2. [Migrate an existing definition](language-format-2.md#migrate-from-format-1).

The built-in `package` builds, cooks and archives a Development game for the host desktop using project settings. The CLI prints the archive path. The built-in `preflight` builds the editor, runs Data Validation and runs the Unreal Smoke filter. Use `run validate` or `run test` for the individual operations. The test step retains `automation.log` and the native `index.json` report under its step directory. It requires a successful editor exit and a consistent, completed report with at least one passing test and no failures. Tests that pass with warnings count as passes. Skipped tests do not count as executed. Invalid or incomplete evidence stops the workflow.

## Compile an Unreal target

From the game checkout, use the built-in workflow to compile Game Development for the native host. An existing pipeline named `build` takes precedence.

~~~powershell
darkhephy plan build --json
darkhephy doctor build --json
darkhephy run build
~~~

To compile a specific role, target or configuration, put a build step in a pipeline. Each step qualifies and invokes the exact discovered target with its native platform and configuration. A bare build uses Game Development.

~~~text
pipeline debug_game {
  build { configuration = debuggame }
}

pipeline compile_editor {
  build { role = editor }
}

environment provisioned {}

pipeline tools {
  environment = @provisioned
  build { role = program target = "HarborTool" }
}
~~~

Use a pipeline with a leading `setup` step to prepare a selected Win64 Unreal source checkout. Add a custom environment when the pipeline also needs worker-provisioned dependencies. A Program-only workflow uses the engine's UBT assembly and bundled .NET host. Program packaging is invalid.

`run` verifies the selected environment before invoking the build. A workflow with an unsupported or ambiguous target stops before setup and engine execution. A build can precede a legacy package in the same workflow. The package still performs its own existing build and cook.

Each attempted build step writes `step-N/build-result.json` with the project, engine root, variant, command and outcome. It records the child exit code when available. A successful standalone build links to its UBT manifest and a retained copy of the matching project target receipt. `binaries` lists nonempty project executable and library products confirmed by both documents. `engine_launch` identifies a verified engine executable, such as the stock executable used by a content-only build. A Program receipt must identify a nonempty launch executable of type `Executable` listed in the UBT manifest. The receipt and executable may reside in the project or engine binaries directories. Unreal writes products in its normal binaries directories. On an up-to-date build, UBT supplies a new manifest for the requested variant and the result lists the verified existing binaries. Preflight keeps its default Editor selection through AutomationTool, then validates and runs smoke tests. Its build report records the command outcome even on an installation that supplies no usable manifest.

On Epic Launcher UE 5.8.4 (CL 58902052, BuildId 55116800), a disposable HarborGame C++ project produced `HarborGame.exe` for Game Development, `HarborGame-Win64-DebugGame.exe` for Game DebugGame and `UnrealEditor-HarborGame.dll` for Editor Development. A repeat Game Development build confirmed the existing executable. Client and Server command mapping has deterministic test coverage. The audited Launcher builds omit both roles. A provisioned UE 5.9.0 source checkout compiled Harbor Game, Editor, Client, Server and Program in Win64 Development. [Build qualification](build-qualification.md)

## Package an Unreal target

A pipeline can build, cook, stage and archive several variants in order.

~~~text
pipeline desktop_packages {
  package { configuration = development }
  package { configuration = shipping }
  package { configuration = debuggame }
}
~~~

The package syntax accepts Game, Client and Server in Development, Shipping and DebugGame. Execution requires target and package-tool evidence for the exact variant. Use `role = client` or `role = server` when the project and engine provide that role. Editor and Program packaging are invalid. Supply `target = "Name"` to disambiguate a role. The name is case-sensitive and the supplied platform must be native. Named `plan` and `doctor` show the target selected for each step. `run` verifies the environment before engine execution.

An explicit ordinary package archives under `step-N/archive` and retains `step-N/stage`. Its `package-result.json` records the selected target, role, configuration, platform, command, outcome and available exit code. A package with an explicit target name also checks that its matching receipt identifies a launch product present in both the stage and archive. The step keeps the AutomationTool console and internal logs. The selected engine identity is available in the named plan and doctor lifecycle reports. A bare package retains its original Game Development behavior and archive layout. Ordinary Win64 Game Shipping passed on Launcher 5.8.4 and 5.9.0 final. Named HarborGame Client and Server packages passed on the official UE 5.9.0 source checkout in Win64 Development. [Build and package matrix](build-qualification.md)

Selected-scene packages support the Game role on Win64. Qualified Launcher releases support legacy Pak. UE 5.9.0 Launcher and the pinned UE 5.9.0 source checkout also support IoStore. Development, Shipping and DebugGame can check the selected maps and strict inventory. Development and DebugGame can also verify boot. Shipping boot is rejected in planning because verification requires runtime log evidence. Each publish uses its nearest preceding strict package. All three configurations can publish from that path. Explicit names require a matching staged executable and receipt. Each verified named target has its own artifact identity. [Qualification results](unreal-package-qualification.md#configurable-win64-packaging)

Format 2 selected-scene steps accept `container = pak`, `container = iostore` or `container = project_default`. Omit the field to retain legacy Pak for selected-scene steps. On the supported 5.9.0 builds, `project_default` passes the setting through to UAT and verifies the staged format that UAT produces. Ordinary packaging continues to use project settings.

```dh
pipeline qa_iostore {
  package { target = "HarborGame" scenes = [@harbor] strict = true container = iostore archive = zip }
  publish { to = @qa }
}
```

`container` controls Unreal's staged files. `archive = zip` exports those verified files as a ZIP. Directory publication can also consume the verified stage directly.

## Prepare a Win64 Unreal source checkout

For the qualified UE 5.9.0 source revision, a leading `setup` lets doctor and plan show machine prerequisites covered by operator policy. Use `run NAME --managed-setup-only` on an already elevated Win64 worker to perform approved machine installation. Resume the selected workflow on a standard worker after verification. [Managed machine setup](unreal-source-prerequisites.md#run-managed-machine-setup)

Choose the source checkout with `--engine` or the worker's `DARKHEPHY_ENGINE_ROOT`. Put `setup` first in the pipeline.

~~~text
pipeline client_drop {
  setup
  package { role = client target = "HarborGameClient" }
}
~~~

~~~powershell
darkhephy plan client_drop --engine 'D:/Projects/UnrealEngine'
darkhephy doctor client_drop --engine 'D:/Projects/UnrealEngine'
darkhephy run client_drop --engine 'D:/Projects/UnrealEngine'
~~~

Plan and named doctor report `preparable` when the selected checkout can supply missing tools. They list the commands without running them. During run, setup uses the checkout's GitDependencies executable if the bundled .NET host or SDK is missing, then builds the selected prerequisites with Epic's scripts. A standalone native build needs UBT. A package can also need AutomationTool and its scripts, the Development Editor, ShaderCompileWorker, UnrealPak and the Shipping Windows bootstrap program. Existing tools are reused. A failed command or missing result stops the run before the next pipeline operation. The run's `source-setup` directory contains command receipts and logs when preparation was needed.

Provision a compatible x64 MSVC toolchain and Windows SDK on the host, and use a checkout with Win64 platform source and any required Epic download access. The source setup runs checkout-local dependency and build commands. Worker dependencies declared in a custom environment retain their existing setup and grant rules.

## Inspect workflow dependencies

Give doctor a built-in workflow or pipeline name to inspect the environment it selects.

~~~powershell
darkhephy doctor validate --engine 'D:/EpicGames/UE/UE_5.7/UE_5.7'
darkhephy doctor qa_drop --file 'Build.dh' --engine 'D:/EpicGames/UE/UE_5.7/UE_5.7'
~~~

The engine recipe supplies only the tools and SDKs needed by the selected operations. For Launcher builds, validation and automation tests check the editor, AutomationTool and bundled .NET. Build and package steps add the compiler and SDK. Package steps also check UnrealPak. The [Launcher qualification matrix](unreal-package-qualification.md#versioned-default-environment) lists those identities. The [UE 5.9.0 source recipe](unreal-source-prerequisites.md) uses the selected source revision to inspect Win64 prerequisites before engine products exist. A custom environment with no `engine.default` ancestor uses only its declared and inherited requirements and can be inspected on any supported CLI host. The selected recipe determines which requirements are checked. The setup step controls whether a run may prepare missing custom dependencies.

For a worker-provisioned tool named compiler and SDK named studio_sdk, set `DARKHEPHY_DEPENDENCY_ROOT` to an absolute directory controlled by the worker operator. Use the following layout. Use `bin/tool` on Linux and macOS and give it execute permission.

~~~text
WorkerDeps/
  tool/id-compiler/version.txt
  tool/id-compiler/bin/tool.exe
  sdk/id-studio_sdk/version.txt
  sdk/id-studio_sdk/include/
~~~

For example, add these declarations to a definition whose engine is already declared.

~~~text
environment studio {
  tool compiler { version = "3.2" }
  sdk studio_sdk { version = "2.4" }
}

pipeline validate_studio {
  environment = @studio
  validate
}
~~~

~~~powershell
$env:DARKHEPHY_DEPENDENCY_ROOT = 'D:/WorkerDeps'
darkhephy doctor validate_studio --file 'Build.dh'
~~~

Place the operator-verified version in each `version.txt`. Use `3.2` for the example compiler and `2.4` for `studio_sdk`. The tool entry must be a readable executable and the SDK include directory must be nonempty. The operator records the version of the installed payload. Doctor trusts that metadata, reads the selected entries directly and never searches PATH or invokes a dependency to discover its version. Requirements inherited from the built-in recipe use Unreal's probes, including when a custom environment adds a constraint to one of them.

Each row gives the state, required constraint, detected version when available and the evidence or action to take. Satisfied means the observed files and metadata meet the requirement. Missing means expected payload is absent. Incompatible means the known version falls outside the constraint. Undetectable means the location or evidence cannot establish the requirement. Exit status 0 means all requirements are satisfied, 2 means invalid arguments or selected workflow or recipe declarations, and 3 means some requirements could not be satisfied or the host or installation could not be inspected. The inspection reads files and host metadata without running the workflow, probing artifact stores, installing dependencies or writing results.

## Preview environment setup

Choose an environment to inspect its dependencies while planning. Add `setup` as the first operation to ask for preparation of missing requirements. A setup-only pipeline previews preparation without adding any engine operations. With no setup, a missing requirement blocks the plan even if the operator has granted preparation.

~~~text
pipeline prepare_studio {
  environment = @studio
  setup
}
~~~

~~~powershell
$env:DARKHEPHY_DEPENDENCY_ROOT = 'D:/WorkerDeps'
$env:DARKHEPHY_PROFILE = 'D:/WorkerConfig/profile.json'
darkhephy plan prepare_studio
darkhephy plan prepare_studio --json
~~~

The plan reuses installed dependencies that satisfy their constraints. With setup, it can propose `activate_staged_dependency`, `extract_managed_archive` or `run_unattended_installer` when an [operator grant](providers.md#environment-preparation-grants) matches the exact version of a missing custom tool or SDK. Each action reports the read source and write destination. An installer action also reports the `execute` effect. JSON includes the pinned `sha256` for archives and installers. An existing incomplete destination, incompatible installation, missing or invalid payload, or absent grant blocks the requirement. Unreal recipe prerequisites and strict package capabilities retain their existing qualification and installed dependencies.

Environment status is `ready` when all requirements are satisfied, `preparable` when all remaining requirements have actions, `blocked` when any requirement has a known blocker or denial, and `unknown` when evidence is incomplete and there is no known blocker. Exit status is 0 for ready or preparable plans and for legacy offline previews, 2 for invalid arguments, bindings, capabilities or profile configuration, and 3 for blocked or unknown environments. Workflows that use only `engine.default` without setup keep the existing offline preview when the Unreal recipe cannot be resolved. An offline preview omits the environment report and carries no dependency-readiness result.

Text and JSON present requirements in kind and name order, and setup actions follow that same order. JSON adds `environment` with the selected `recipe`, `status`, any recipe-level `reason`, and `requirements`. Requirement rows include `kind`, `name`, `inspection`, `disposition`, `detail`, `required_version`, and `detected_version` or a planning `reason` when available. A setup step includes `setup.actions`, which is empty when every requirement is reused or no action is available. A blocked plan can still show actions for other requirements.

Planning checks metadata, directory state and configured payloads without writing files or starting a process. Preparation verifies the installed layout after materializing the private result.

## Run with a selected environment

Run the example pipeline with `darkhephy run prepare_studio --out reports/setup`. To prepare and then validate assets in one invocation, use the [CI example definition](../examples/ci/Build.dh) on a qualified Windows x64 worker.

~~~powershell
darkhephy plan studio_setup --json
darkhephy run studio_setup --out reports/first
darkhephy run studio_validate --out reports/reuse
~~~

Use a grant for the example SDK `studio_sdk` at version `2.4`. The first run prepares the SDK if missing. The second verifies the installed SDK before validation without a setup step. See the [CI worker recipe](ci.md) for the dependency layout and service environment.

A run uses the planner's ordered actions. It checks environment blockers, engine capabilities, applicable store permissions, and output paths before preparation. A setup-only pipeline can prepare custom tools and SDKs without an installed engine or project file.

A pipeline without setup verifies its selected dependencies and can use workers prepared outside Dark Hephy. It fails on missing, incompatible or unreadable dependencies. Setup can fill in missing custom dependencies with matching operator grants and reuses compatible installations. Existing incomplete or incompatible installations require manual correction. Preparation writes are available on Windows x64 with a local fixed NTFS root. Linux and macOS can run with externally prepared custom dependencies. A pipeline that inherits `@engine.default` and has engine work also needs a qualified engine and the installed prerequisites for its operations. Engine acquisition stays with the operator. Pipelines using the implicit or explicit engine default without setup retain their legacy runtime behavior.

After preparation, the run inspects its requirements again and checks applicable engine capabilities before starting dependent work. Subsequent workflow child processes receive an absolute executable path in `DARKHEPHY_TOOL_<NAME>` for each selected custom tool and an absolute installation root in `DARKHEPHY_SDK_<NAME>` for each selected custom SDK. Names are uppercased, so the compiler and console entries above become `DARKHEPHY_TOOL_COMPILER` and `DARKHEPHY_SDK_CONSOLE`. Child scripts can invoke the selected tool by its variable and find SDK headers under the SDK root's `include` directory. The same variables apply to externally prepared workers. The CLI inherits the rest of the child environment and leaves the parent's environment and PATH intact.

The run writes `environment.json` under the run output for a custom environment or explicit setup. It records attempted actions in plan order, including installed, reused and failed outcomes, and records the final requirement inspections when reached. A no-op setup reports an empty preparation list. Blocked runs rejected before the output directory is claimed report the reasons on the console. An error or cancellation stops subsequent steps and publication. A run can retain dependencies that were successfully installed before a later action failed. On retry, satisfied requirements are reused. Ctrl+C requests cancellation. A running engine process can finish before the CLI stops at the next launch or step boundary.

## Review packaged content

[Milestone 6 Phase C qualification](content-qualification-acceptance.md) records the policy outcomes across the Launcher and source Win64 container matrix.

Select a [format 2 content policy](language-format-2.md#content-policies) on a Win64 Game package with explicit scenes. Qualified UE 5.9.0 Launcher and pinned source installations support Pak and IoStore, including companion Pak files and plugin mounts. The verifier evaluates each staged package against its resolved policy before export or publication. `check` and `plan` preview the selection without cooking or writing reports.

```text
format 2
engine unreal {
    project = "HarborGame.uproject"
    scenes = { harbor = "/Game/Maps/Harbor" }
}
content_policy review {
    editor_content = report
    restricted_content = report
    unlisted_maps = report
    restricted_paths = ["/Game/Prototypes/"]
    allowed_paths = ["/Game/Prototypes/Shared/"]
}
content_policy release {
    editor_content = block
    restricted_content = block
    unlisted_maps = block
    restricted_paths = ["/Game/Prototypes/"]
    allowed_paths = ["/Game/Prototypes/Shared/"]
}
store qa { provider = directory path = "artifacts/qa" }
store production { provider = directory path = "artifacts/production" }
pipeline deliver_qa {
    package { configuration = development scenes = [@harbor] container = iostore strict = true content_policy = @review }
    publish { to = @qa }
}
pipeline deliver_release {
    package { configuration = shipping scenes = [@harbor] container = iostore strict = true content_policy = @release }
    publish { to = @production }
}
```

Run `darkhephy run deliver_qa --engine PATH --out review-run` to qualify and publish the QA build. Run `darkhephy run deliver_release --engine PATH --out release-run` for the production build. Open each package step's `content-report.json` to review its warnings and blocks. The verifier reads staged container listings, including expected dependencies and unexpected packages. The Unreal catalog covers the installed `/Engine/BasicShapes/` and reviewed `/Engine/Editor*/` resource directories. A project exception only suppresses a restricted-path finding.

For separate menu-plus-level and menu-plus-test builds, list each pair in its own package step. Select a policy with `unlisted_maps = report` to identify any other shipped map or `unlisted_maps = block` to fail the package step and keep the evidence. Each package compares the staged map IDs directly with its own scene list. A map that the dependency inventory already expected can still be unlisted. List streamed sublevels explicitly if they should ship. The built-in `/Engine/Maps/Entry` startup map is exempt. The report includes `selected_scenes` and an `unlisted_maps` count when this rule is active.

The report records normalized policy rules, build identity, observed container mode, counts and findings ordered by canonical package ID and rule kind. Each finding includes its severity, matched path, reason and whether the package was expected. Its evidence points to the staged container, entry and retained listing. Use the adjacent `inventory.json` to inspect inventory failures and package verification results. An incomplete inventory may yield partial findings and is reported as `incomplete`, even when the finding count is zero.

Each rule uses its own severity. Any blocking finding fails the package and stops downstream steps, while the run retains its stage, inventory and report. With strict inventory, a warning explains an unexpected ID only when a report finding matches that exact ID and no rule blocks it. `unexpected` keeps the full list, and `explained_unexpected` and `unexplained_unexpected` show how the verifier handled it. Missing required content, unexplained extras in strict mode, invalid or incomplete inventory, a failed cook or boot, and invalid executable evidence still fail the step.

Export and publication require a strict package. The export result, directory manifests and receipts, and HTTP receipts carry the report SHA-256 and warning and explained-extra counts. HTTP sends the digest in `X-DarkHephy-Content-Report-SHA256`. Keep `content-report.json` with the run evidence to inspect the findings behind the digest. A different policy result has its own publication key even when the ZIP payload bytes match. Each publish step uses the verified product and policy evidence from its nearest preceding package. When a run selects content policies, publication checks destination access at the publish step after package verification succeeds.

## Publish a verified QA package

For a CI job, start with the [shared QA ZIP definition and worker](ci.md#typed-harbor-qa). Keep the selected source, profile, typed inputs, plan and doctor records with the run. Retain the content report from a blocked package. For a completed drop, retain the store receipt, manifest and archive and compare them with the producer's evidence before handing the drop to QA.


Copy [the Harbor example](../examples/project/Build.dh) into your game checkout as `Build.dh`. Update the project path and map IDs to match your game. The example uses two `/Game` map package names, selects both maps, boots into `harbor`, verifies the package strictly and publishes the verified stage to the `qa` directory store.

Provision an exact Epic Launcher build from the [Unreal qualification matrix](unreal-package-qualification.md#build-matrix), spanning 5.3.2 through 5.9.0 final, with its Win64 components and matching toolchain. Verified publication supports Win64 Game Development, Shipping and DebugGame. The adapter uses an isolated project copy with the selected container mode. UE 5.9.0 source workers can use the [pinned checkout and source setup workflow](#prepare-a-win64-unreal-source-checkout). To publish two configurations to one store, follow each strict package with its own publish step. Omit boot from a Shipping package. Include the project's default map in the selected scenes if the cook includes it. The 5.9.0 final Shipping control rejected a project default outside the selected set.

For a private local trial, leave `DARKHEPHY_PROFILE` unset and use the sample's relative `artifacts/qa` store. That path resolves beneath the directory containing `Build.dh`. Point the engine variable to the actual installation and run:

```powershell
$env:DARKHEPHY_ENGINE_ROOT = 'D:/EpicGames/UE/UE_5.8/UE_5.8'
darkhephy check
darkhephy doctor qa_drop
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

Pass `--file PATH` to `check`, `doctor`, `plan` or `run` to use a definition other than `Build.dh`. Build and package targets must match the CLI's native desktop platform.

| Command | What it does |
| --- | --- |
| `darkhephy check` | Validates the whole definition, scene and publish bindings, and authorization and paths for every declared store. It needs no installed engine or game assets. Paths may require filesystem access. |
| `darkhephy plan NAME` | Resolves the named workflow, capabilities and available environment evidence without executing steps. Legacy bare package and preflight previews work without Unreal. Build requests, explicit package variants and selected-scene packages use the engine supplied by `--engine UE_ROOT` or `DARKHEPHY_ENGINE_ROOT`. Planning checks destination policy and prints the path for each selected publish step. |
| `darkhephy doctor NAME` | Inspects the named workflow's build requests and dependencies. Add `--json` for the ordered steps and requirement states. |
| `darkhephy run NAME` | Resolves the same workflow, locates the project and engine tools, and executes the steps in order. It stops at the first failure. Qualified builds execute here. Explicit package variants are available for inspection only. |

`darkhephy plan NAME --json` prints a single object with `workflow`, `engine_provider`, `host_target` and ordered `steps`. Each step has `operation` and `required_capabilities`. A package step includes `package` when it has options. Its `scenes` array and `boot` object use `name` and `asset_id` strings. Its `strict` field is a boolean. Format 2 adds the resolved `package.name` and `publish.name` where applicable. [Package artifact names](language-format-2.md#package-artifact-names) Publish steps include a `publish` object with the write effect, directory provider, store name, resolved path, one-based `package_step` and the package's planned build identity. The `host_target` field describes the host. If the workflow uses explicit build syntax, build and package steps include a `build` object with `role`, `configuration` and `platform`. The object includes `target` for each qualified request. Named doctor uses the same step and dependency fields. Resolved publication paths and setup preparation previews are available in `plan`.

For example, preview the `shipping_qa` pipeline in your definition against an installed engine:

```powershell
darkhephy plan shipping_qa --engine 'D:/EpicGames/UE/UE_5.8/UE_5.8' --json
darkhephy doctor shipping_qa --engine 'D:/EpicGames/UE/UE_5.8/UE_5.8'
```

A discovered target indicates metadata eligibility. Environment status covers the selected recipe and any preparation. Compilation, cooking, staging, boot and the verified store commit require execution. [Unreal discovery and qualification limits](unreal-target-discovery.md)

## Inspect results and retry

Runs write under `.darkhephy/runs/<run-id>/` or to a fresh directory selected with `--out PATH`. In the sample, inspect `step-1/inventory.json` under that run directory. The report's file paths are relative to the adjacent `stage` directory. Compare the expected and observed package lists and inspect `missing`, `unexpected` and `errors` for discrepancies. Inspect the boot result and retained logs alongside the inventory. Strict verification failures stop publication and retain the available evidence. The qualification harness writes a separate `repeat-differences.json` when comparing file hashes across independent cooks. With non-strict scene selection, extra packages are reported, while missing required packages, evidence errors or a failed requested boot still fail the step. [Inventory and retained evidence](unreal-package-qualification.md#native-cli)

After a successful publish, the CLI prints the path to `<store>/<key>/receipt.json`. That receipt indexes the verified payload in the adjacent `files/` directory with file sizes and SHA-256 digests. If publication fails or is interrupted, inspect the diagnostic and completed receipt before retrying. After fixing the problem, run the workflow with a fresh output directory. The CLI cooks again. The provider verifies and reuses an existing drop for the same manifest, reclaims abandoned private staging under the store lock and fails on a conflicting drop. A new cook can change file digests and produce a different key. [Directory store behavior](providers.md#directory-qa-drops)

The [v1.0 design](README.md) describes planned workflows and integrations, including lighting bakes, source change sets and CI reporting. The [CI guide](ci.md) identifies the assumptions in the reference job samples.
