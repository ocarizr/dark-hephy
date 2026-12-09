# Dark Hephy

Dark Hephy runs Unreal Engine workflows from a small, versioned `.dh` file. The local MVP builds an editor, validates assets, runs Unreal smoke tests, and packages a development game for the host desktop.

## First run

Build [DarkHephy.sln](DarkHephy.sln) in Visual Studio 2026 with MSVC v145, select Release x64, and put `out/windows-x64/Release` on PATH. In the game checkout:

```powershell
$env:DARKHEPHY_ENGINE_ROOT = 'C:/Program Files/Epic Games/UE_5.8'
darkhephy init
darkhephy check
darkhephy doctor
darkhephy plan preflight
darkhephy run preflight
darkhephy run package
```

If the checkout has several games, use `init --project PATH`. A minimal definition and an optional custom workflow look like this:

```dh
format 1
engine unreal { project = "Harbor/Harbor.uproject" }
pipeline qa { validate package }
```

Run `darkhephy run qa` to execute those steps in order. Built-ins are `preflight`, `validate`, `test` and `package`. Preflight builds the editor, runs the Data Validation commandlet, then runs Unreal's Smoke filter. Engine output streams to the console. Smoke tests retain the engine log and native JSON report. A failed step stops the workflow. Runs write under `.darkhephy/runs` or an explicitly selected **new** directory (`--out PATH`). The package archive is printed at the end of its step.

The MVP accepts one Unreal resource, its project path and scene aliases, and ordered pipelines of validate, test and package operations. `darkhephy check` validates explicit package scene selections offline. Unreal uses project settings for bare packages. The exact Epic Launcher builds in the Unreal qualification matrix support scene selection, boot verification and strict inventory for Win64 Development legacy Pak. Use `darkhephy plan NAME --json` to preview the resolved provider, host target, operations and required capabilities. [JSON plan contract](docs/workflows.md#preview-a-local-workflow) · [Unreal qualification matrix](docs/unreal-package-qualification.md#build-matrix)

The [v1.0 specification](docs/README.md) also describes planned features, including stores, additional package configurations, isolated light bakes, JUnit reporting, workspace leasing and VS Code support. Use a separate game checkout per concurrent run. See [native development](docs/native-development.md) for tests and release procedures.

## License and product credit

Dark Hephy's [custom attribution license](LICENSE) permits royalty-free private and commercial use. If you use Dark Hephy to develop or build a public or commercial product or service, copy the line from the [credits.txt](credits.txt) shipped with your version into a place your users can find, such as a game's credits screen. This applies even if Dark Hephy runs only in CI.

> Built with Dark Hephy, developed by Rafael Ocariz.
