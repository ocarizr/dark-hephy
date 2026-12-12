# Unreal Engine 5.9.0 source prerequisites

Source recipe version 1 covers a Windows x64 host and Win64 target with Epic's UE 5.9.0 Git revision `3eff67728f3af055923319b71972e86b39cc77bd` and changelist `0`. The source identity uses the version and changelist in `Engine/Build/Build.version`, the source project layout and Git HEAD. It can resolve on a fresh checkout before UnrealBuildTool or the editor exists. A source archive without Git metadata, an ambiguous Git ref or a different revision returns an unresolved recipe with the supported revision and the standalone custom environment option. The Launcher build uses its own identity and recipe. [Source lifecycle evidence](unreal-target-discovery.md)

## Inspect a selected pipeline

From a project directory with a named pipeline that selects or inherits `engine.default`, run the following commands.

~~~powershell
darkhephy check
darkhephy doctor inspect_client --engine 'D:/Projects/UnrealEngine' --json
darkhephy plan inspect_client --engine 'D:/Projects/UnrealEngine' --json
~~~

Use a pipeline with the operation to inspect, such as `pipeline inspect_client { package { role = client } }` in a project with known Client and Editor target rules. Target metadata and eligibility still apply. `check` validates the definition offline. Doctor and plan for a pipeline without a leading `setup` report the same source prerequisite rows. An unsatisfied prerequisite yields exit 3 when the definition and target are otherwise valid. For the supported Win64 UE 5.9.0 source revision, a leading `setup` also previews machine and checkout preparation for the selected pipeline. A standalone custom environment continues to use its own declarations and the source adapter's lifecycle preflight. [Workflow setup](workflows.md#prepare-a-win64-unreal-source-checkout)

| Selected operation | Machine prerequisites | Checkout prerequisites |
| --- | --- | --- |
| Validate or test | x64 VC++ v14 runtime files for the editor and its helpers, including app-local placement where supplied | Editor commandlet and ShaderCompileWorker |
| Build | x64 MSVC compiler, linker, headers and static CRT libraries, plus the Windows SDK headers, libraries and resource compiler | Win64 UBT source registration, a GitDependencies payload marker, generated UBT and the bundled x64 .NET SDK and Core runtime |
| Build editor | Same as build | Build prerequisites plus AutomationTool, which the current build-editor preflight expects |
| Package | Build and editor-launch prerequisites | Build and editor-launch prerequisites, plus AutomationTool, core and Win64 UAT scripts, the bundled .NET Desktop runtime, UnrealPak and the Win64 Shipping BootstrapPackagedGame helper |

The machine probes use the existing Visual Studio layout search and Windows Kits registry evidence. For custom layouts, set `DARKHEPHY_MSVC_ROOT` to the absolute directory containing versioned `VC/Tools/MSVC` entries, or `DARKHEPHY_WINDOWS_SDK_ROOT` to the absolute Windows Kits `10` root. Rows report the observed file, version or corrective action and identify the prerequisite as machine or checkout. The checkout marker is the Win64 zlib static library supplied by GitDependencies. File presence samples preparation and leaves individual modules, the full dependency manifest, payload integrity, runtime DLL loading and toolchain selection to execution qualification.

The source recipe covers the serviced Visual Studio 2026 MSVC line used in BLD-03D and UE-02. It reads the compiler product version from `cl.exe`, accepting 14.50.35723 through 14.50.99999. Epic's checkout configuration bans builds of that line through 14.50.35722. UBT also lists other compiler families. Those families can be used through an externally prepared custom environment. The Windows SDK bounds are 10.0.22621.0 through 10.9.99999.0, from `Engine/Config/Windows/Windows_SDK.json`. The source recipe checks the bundled .NET 10 SDK and applicable .NET 10 frameworks, based on `GetDotnetPath.bat` and the UBT and UAT .NET targets. On the qualification workstation, BLD-03D and UE-02 used compiler 14.50.35739 in family folder 14.50.35717, Windows SDK 10.0.26100.0 and bundled .NET SDK 10.0.203. These values record past runs. Epic's `Setup.bat` also installs GameInput. The inspected headless operations have no demonstrated dependency on GameInput, so the recipe leaves it to project-specific qualification. [Prior source builds and packages](build-qualification.md#ue-59-source-matrix)

## Preview a managed machine install

The project requests preparation with a leading `setup` step.

~~~text
pipeline build_game {
  setup
  build { role = game }
}
~~~

On a worker whose matching UE checkout, MSVC and bundled tools are ready but whose Windows SDK is absent, the operator can provide this schema 1 profile at `D:/WorkerConfig/profile.json`.

~~~json
{
  "schema": 1,
  "managedInstall": {
    "recipes": {
      "win64-sdk-26100": {
        "revision": "1",
        "platform": "Win64",
        "component": "windows_sdk",
        "version": "10.0.26100",
        "payload": "D:/WorkerPayloads/26100/sdksetup.exe",
        "sha256": "0000000000000000000000000000000000000000000000000000000000000000",
        "arguments": ["/quiet", "/norestart", "/features", "+"]
      }
    },
    "grants": {
      "win64-sdk-26100": {
        "revision": "1",
        "platform": "Win64",
        "component": "windows_sdk"
      }
    }
  }
}
~~~

Replace the example SHA-256 with the independently verified digest for the operator-staged payload. The operator validates the declared installer version, unattended arguments and completeness of the offline layout against the approved package. The preview checks the selected component version against the source recipe and reads the local executable to verify its pin. Future execution qualification must establish the installer's actual behavior and validate any files it consumes. Keep the profile and payload under operator control outside the project. An existing schema 1 profile can omit `managedInstall`. Its `prepare` grants continue to apply to worker-local custom dependencies.

Each managed recipe covers one of `msvc`, `windows_sdk` or `unreal_vc_runtime`. A grant must match the recipe name, revision, platform and component. For each missing requirement, exactly one compatible recipe may have a matching grant. A satisfied prerequisite needs no grant. Use a readable absolute path on local NTFS for the pinned executable. Checkout actions remain scoped to the engine checkout. If checkout setup needs to build the editor or ShaderCompileWorker, the plan includes the compiler and SDK those actions require.

~~~powershell
$env:DARKHEPHY_PROFILE = 'D:/WorkerConfig/profile.json'
darkhephy doctor build_game --engine 'D:/WorkerEngines/UE-5.9.0'
darkhephy plan build_game --engine 'D:/WorkerEngines/UE-5.9.0' --json
~~~

With the verified payload in place, both previews report `windows_sdk` as missing and preparable and identify the same setup action. This excerpt shows the fields that describe the machine change.

~~~json
{
  "action": "install_machine_prerequisite",
  "recipe": "win64-sdk-26100",
  "revision": "1",
  "platform": "Win64",
  "scope": "machine",
  "components": ["windows_sdk"],
  "version": "10.0.26100",
  "permissions": ["administrator"],
  "restart_possible": true,
  "execution_authority": "unavailable"
}
~~~

Doctor and plan are read-only. They return 0 for a preparable plan and 3 for blocked or unknown prerequisites. In 0.4.2, run returns 3 before checkout setup or run output when a managed machine install is required. Prepare the machine prerequisite externally to run that pipeline. The administrator permission describes what the install would require. A matching profile grant authorizes the proposal and execution authority remains unavailable in this release.

## Read-only workstation verification

Named doctor and plan returned ready for HarborGame Client Development build and package, and for validation, on the local source checkout. The build, package and validation reports contained 7, 15 and 3 satisfied prerequisites respectively. Inspection observed the bundled Core and Desktop runtimes at 10.0.7 and the machine's VC++ runtime at 14.51.36247. The project paths and timestamps, Git HEAD and tracked status, and sampled engine product hashes and timestamps matched before and after the probes.

## Fresh-worker baseline

Use a resettable Windows x64 VM or an ephemeral Windows x64 CI agent. Start from a snapshot or image with the following baseline.

- A supported Windows x64 installation with normal Windows updates and Git.
- A released or separately built x64 Dark Hephy executable that contains source recipe version 1.
- A dedicated worker identity with access to the project, its own writable checkout and scratch paths, and approved access to Epic's licensed Git checkout and dependency payloads. Use the operator's approved Microsoft payload source for later toolchain qualification.
- Begin with the target MSVC toolset and Windows SDK absent. Record preexisting runtimes, including any VC++ Redistributable supplied by the base image. Leave generated Unreal products and GitDependencies payloads absent for the initial checkout probe.
- Record the Windows image, checkout revision, worker permissions, toolchain and SDK evidence before and after the later qualification and reset the worker between runs.

The repository configures a preprovisioned GitHub Actions `windows-2025-vs2026` runner for Dark Hephy's own build and test jobs. The engine CI examples declare operator-provided workers. The checked-in configuration identifies no disposable worker with the baseline and approved Epic access above. A suitable VM or ephemeral agent is a dependency for fresh-worker qualification. PROV-01 uses disposable fixtures and read-only inspection of the existing development checkout. A successful inspection establishes the reported prerequisite evidence. Fresh-machine provisioning and the toolchain that UBT selects require separate execution evidence.
