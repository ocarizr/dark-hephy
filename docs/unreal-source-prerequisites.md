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

The sample is a profile shape. Use an operator-qualified executable, declared component version, unattended arguments and independently verified SHA-256. Plan and doctor check the version against the source recipe and verify the executable pin. Existing schema 1 profiles can omit `managedInstall`. Their `prepare` grants continue to apply to worker-local custom dependencies.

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
  "execution_authority": "administrator_required"
}
~~~

Doctor and plan are read-only. They return 0 for a preparable plan and 3 for blocked or unknown prerequisites. The execution authority field reflects the current worker token. An already elevated administrator sees `administrator_available`. A standard worker sees `administrator_required`.

## Run managed machine setup

Use a dedicated Windows x64 worker with an already elevated administrator token. Run the installer phase with the explicit flag, then run the workflow from a standard worker.

~~~powershell
# Already-elevated administrator worker
$env:DARKHEPHY_PROFILE = 'D:/WorkerConfig/profile.json'
darkhephy run build_game --engine 'D:/WorkerEngines/UE-5.9.0' --managed-setup-only

# Standard worker, after the machine phase succeeds
darkhephy run build_game --engine 'D:/WorkerEngines/UE-5.9.0'
~~~

The flag requires a supported source environment and a leading `setup`. This invocation performs only machine actions. Checkout setup, custom dependency preparation, project and Unreal processes, run products and publishing run in the separate standard worker invocation. A phase whose machine requirements are already satisfied returns 0 without launching an installer. The CLI uses the elevated worker's existing token and launches the approved executable directly through Windows. The operator provides the quiet and no-restart switches supported by the chosen executable. [Win32 process creation](https://learn.microsoft.com/windows/win32/api/processthreadsapi/nf-processthreadsapi-createprocessw)

### Supported installer inputs

- Win32 x86 and x64 PE `.exe` files on a native Win64 worker. The application must accept Windows CRT-compatible argument quoting. Empty strings, spaces, quotes and backslashes are passed as literal argument data. The profile's argument array is authoritative.
- A self-contained offline executable, or a self-contained offline layout rooted at the executable's parent directory. The executable's SHA-256 must match its profile pin. Stage the complete layout under operator control and validate the identity of every consumed input before approving the recipe. Dark Hephy checks that the profile and layout are inside administrator-owned directory chains below the drive root on fixed local NTFS. It rejects reparse points and hard-linked files, checks ownership and DACLs and holds read-only locks on the existing layout through execution. A layout can contain up to 8,192 entries. A standard worker may have read access to the profile and staged files. Place the profile and payload in separate protected directories and keep both outside the checkout. Prefer a dedicated administrator identity for the install worker.
- Quiet executables that honor the no-restart arguments, finish all install work within 45 minutes and keep their installer children in the Windows job. This revision supports local, contained process trees and an environment limited to Windows system paths and protected temporary storage. Shell scripts, direct MSI/MSP invocation, network bootstrappers, external layout directories and recipes requiring deferred or out-of-job execution are outside this contract. The operator's review must cover child executables, installer behavior, argument paths and side effects. The job supervises the approved process tree. Its processes have the administrator worker's access to the machine. [Windows Job Objects](https://learn.microsoft.com/en-us/windows/win32/procthread/job-objects)

An example on fixed local NTFS is `D:\WorkerPayloads\26100\sdksetup.exe`, with `D:\WorkerPayloads`, `26100` and all of its entries owned by the built-in Administrators group or SYSTEM. Only these two principals may have effective write grants on managed inputs. The worker retains the first 8 KiB of combined stdout and stderr as printable diagnostics. Protect console logs as operator data.

### Outcomes and continuation

The machine phase prints one JSON record per attempted action. Records identify the recipe and component and carry a typed outcome, the installer exit code when available, verification evidence for successful actions, and bounded diagnostics.

| Outcome | Operator action |
| --- | --- |
| `installed` | The installer exited 0 and an independent inspection observed the approved component version. Resume under a standard worker after the entire phase succeeds. |
| `reused` | Fresh inspection observed a satisfied prerequisite while processing the plan. No launch was needed. |
| `restart_required` | The installer returned 3010 or 1641. Restart the worker, rerun doctor, then resume under a standard worker. |
| `failed` | Correct the reported policy, authority, version or installer problem. After launch, inspect the machine for partial changes before retrying. |
| `cancelled` | Cancellation stops the job tree. Inspect the machine for partial changes before retrying. |

Exit 0 means the machine phase verified its requirements. Exit 3 means the environment is blocked or the machine phase stopped on failure, cancellation or restart. The phase does not persist restart state across invocations. Follow the restart instruction before resuming a workflow. Dark Hephy re-probes current machine state on each invocation. [Windows Installer exit codes](https://learn.microsoft.com/en-us/windows/win32/msi/error-codes)

### Controlled qualification

The native `ProvisioningTests` suite uses a harmless installer executable. It launches a child, exits before the child, and has the child write headers and version metadata to a disposable test directory. The independent dependency probe reads those files. The standard-worker tests cover job completion, bounded diagnostics, literal arguments, a denied grant, changed arguments and payload, reuse, success without the component, nonzero and restart exit codes, and cancellation of the remaining child tree. The CLI contract exercises read-only plan and doctor, an insufficient worker token, a machine-only invocation with an already satisfied environment, and downstream nonexecution. No actual MSVC or Windows SDK installer is part of this fixture.

To reproduce the standard-worker check from Developer PowerShell, run the native test and the selected CLI contract.

~~~powershell
$env:DARKHEPHY_UNTRUSTED_FIXTURE = 'must-not-inherit'
vstest.console.exe out/windows-x64/Release/provisioning_test.dll /Settings:build/tests.runsettings
$env:DARKHEPHY_BINARY = 'out/windows-x64/Release/darkhephy.exe'
python -m pytest python/tests/test_cli.py -k managed_source_install_policy
~~~

The full elevated path is opt-in. On a disposable native Windows x64 VM, build the solution and stage the resulting `provisioning_fixture.exe` in a new protected directory below the drive root. From the already elevated worker PowerShell, set the absolute path to that protected fixture and run the native authority test.

~~~powershell
$env:DARKHEPHY_MANAGED_TEST_FIXTURE = 'C:/ManagedTestPayload/provisioning_fixture.exe'
vstest.console.exe out/windows-x64/Release/provisioning_test.dll /Tests:ManagedAuthorityBoundaryUsesTheActualWorkerToken /Settings:build/tests.runsettings
~~~

The test compares the staged and built fixture digests before opting in to administrator execution. It writes its result to the disposable test directory. Restore the VM snapshot after the run.

Local qualification used the standard workstation token with MSBuild 18.11 and the v145 toolset. Release code analysis and formatting checks passed, with 113 native tests passed and pytest reporting 457 passed and 48 skipped. It exercised the production argument, process-tree, policy recheck and verification code with disposable fixture files, plus the CLI authority denial and read-only contracts. A disposable elevated worker was unavailable. The full protected-layout launch and real toolchain installers remain unqualified.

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
