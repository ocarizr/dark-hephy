# Dark Hephy

Dark Hephy runs Unreal Engine workflows from a small, versioned `.dh` file. It compiles Unreal targets, validates assets, runs Unreal smoke tests, and builds Game packages in Development, DebugGame and Shipping on qualified workers.

## First run

Build [DarkHephy.sln](DarkHephy.sln) in Visual Studio 2026 with MSVC v145, select Release x64, and put `out/windows-x64/Release` on PATH. In the game checkout:

```powershell
$env:DARKHEPHY_ENGINE_ROOT = 'C:/Program Files/Epic Games/UE_5.8'
darkhephy init
darkhephy check
darkhephy doctor preflight
darkhephy plan preflight
darkhephy run preflight
darkhephy run package
```

If the checkout has several games, use `init --project PATH`. Init writes a minimal format 2 definition. Add a pipeline to create a custom workflow.

```dh
format 2
engine unreal { project = "Harbor/Harbor.uproject" }
pipeline qa { validate package }
```

Run `darkhephy run qa` to execute those steps in order. Built-ins are `preflight`, `validate`, `test`, `package` and `build`. Use `darkhephy run build` for a standalone Game Development build on the native host. Preflight builds the editor, runs the Data Validation commandlet, then runs Unreal's Smoke filter. Engine output streams to the console. Smoke requires Unreal to exit successfully and produce a completed report with at least one executed test and no failures. The step retains the engine log and native JSON report. A failed step stops the workflow. Runs write under `.darkhephy/runs` or an explicitly selected **new** directory (`--out PATH`). The package archive is printed at the end of its step. [Configure and inspect builds](docs/workflows.md#compile-an-unreal-target)

Dark Hephy accepts one Unreal resource, scene aliases, directory stores and ordered pipelines. Bare packages use project settings. The [QA workflow guide](docs/workflows.md#publish-a-verified-qa-package) shows how to select maps, verify the boot map and package inventory, and publish the verified stage. The qualification matrix covers standalone compilation on Launcher and source engines, ordinary Shipping packages on Launcher 5.8.4 and 5.9.0 final, and strict Win64 Game legacy Pak packages on exact Launcher builds through 5.9.0 final. See the [build and package release matrix](docs/build-qualification.md) for evidence by configuration.

Format 2 parameters take [typed CLI, CI and environment inputs](docs/language-format-2.md#typed-parameters-and-field-reads). The [Harbor QA example](docs/ci.md#typed-harbor-qa) uses the same named package and publish pipeline locally and in the Jenkins, Horde, TeamCity and CircleCI worker examples. Workflows can pass a version-pinned cloud secret to an [operator-approved consumer](docs/secret-stores.md).

Existing format 1 files continue to work. See [migrating to format 2](docs/language-format-2.md#migrate-from-format-1) to update an existing definition.

## Unreal Engine 5.9 delivery

On qualified Windows x64 workers, Dark Hephy exports verified ZIP or ZIP64 packages from strict Pak and IoStore staging. Reuse named content policies to report prototype findings or block a production drop. Publish immutable archives to local folders, operator-approved SMB destinations, or approved HTTPS APIs. [Packaging and publication](docs/workflows.md#publish-a-verified-qa-package) · [CI examples](docs/ci.md#typed-harbor-qa)

Prepared source workers can use the [UE 5.9 provisioning recipe](docs/unreal-source-prerequisites.md) with separately approved Microsoft payloads. Perforce studios can [produce a precompiled Editor bundle](docs/ugs-editor-bundles.md), configure [stock UnrealGameSync archive discovery](docs/ugs-perforce-publication.md), and update the UGS application independently. See the [Milestone 6 acceptance matrix](docs/milestone-6-acceptance.md) for exact live and fixture coverage.

## Build environments

Use `darkhephy doctor NAME` to inspect the selected workflow's dependencies and `darkhephy plan NAME --json` to preview readiness. The built-in Unreal recipe inspects the installed editor, AutomationTool, bundled .NET, UnrealPak, MSVC and Windows SDK as needed for the selected operations on the exact qualified Windows x64 builds. On supported source workers, explicit setup can provision the pinned Microsoft prerequisites from operator-approved payloads. Launcher workers use their externally prepared toolchain.

A custom `environment` can inherit `@engine.default` and pin studio tools or SDKs. Use an externally prepared worker, or add `setup` first to allow preparation of missing custom dependencies with exact-version operator grants on Windows x64. Runs verify the selected requirements and give child processes the resolved custom tool and SDK paths. See [worker setup and verification](docs/workflows.md#run-with-a-selected-environment), [CI examples](docs/ci.md) and [qualification evidence](docs/environment-qualification.md).

The [v1.0 specification](docs/README.md) also describes planned features, including isolated light bakes, JUnit reporting, workspace leasing and VS Code support. Use a separate game checkout per concurrent run. See [native development](docs/native-development.md) for tests and release procedures.

## License and product credit

Dark Hephy's [custom attribution license](LICENSE) permits royalty-free private and commercial use. If you use Dark Hephy to develop or build a public or commercial product or service, copy the line from the [credits.txt](credits.txt) shipped with your version into a place your users can find, such as a game's credits screen. This applies even if Dark Hephy runs only in CI.

> Built with Dark Hephy, developed by Rafael Ocariz.
