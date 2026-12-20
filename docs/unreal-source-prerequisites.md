# Unreal Engine 5.9.0 source prerequisites

For CI, bind the [administrator and standard-worker phases](ci.md#source-build-on-a-disposable-windows-worker) to the same Windows instance. The [Milestone 6 acceptance matrix](milestone-6-acceptance.md) identifies the pinned SDK, the observed cold-to-package sequence, and the controlled restart cases.

Source recipe version 2 covers a Windows x64 host and Win64 target with Epic's UE 5.9.0 Git revision `3eff67728f3af055923319b71972e86b39cc77bd` and changelist `0`. The source identity uses the version and changelist in `Engine/Build/Build.version`, the source project layout, and either Git HEAD or a verified Perforce import. Discovery can resolve on a fresh checkout before UnrealBuildTool or the editor exists. The Launcher build uses its own identity and recipe. [Source lifecycle evidence](unreal-target-discovery.md) · [Perforce import attestation](perforce-source.md#engine-import-attestation)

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
| Validate or test | x64 VC++ v14 runtime files for the editor and its helpers, including app-local placement where supplied. Setup adds build prerequisites if it must build the missing editor or ShaderCompileWorker. | Editor commandlet and ShaderCompileWorker |
| Build | x64 MSVC compiler, linker, headers and static CRT libraries, plus the Windows SDK headers, libraries and resource compiler | Win64 UBT source registration, a GitDependencies payload marker, generated UBT and the bundled x64 .NET SDK and Core runtime |
| Build editor | Build prerequisites and the .NET Framework SDK | Build prerequisites for a named Editor target. The default editor path uses AutomationTool |
| Package | Build and editor-launch prerequisites and the .NET Framework SDK | Build and editor-launch prerequisites, plus AutomationTool, core and Win64 UAT scripts, the bundled .NET Desktop runtime, UnrealPak and the Win64 Shipping BootstrapPackagedGame helper |

### .NET Framework SDK selection

The pinned source's `SwarmInterface.Build.cs` requires .NET Framework SDK 4.6.0 or newer on Win64 x64. `MicrosoftPlatformSDK.TryGetNetFxSdkInstallDir` tries the `4.6.2`, `4.6.1` and `4.6` directories under `UE_SDKS_ROOT/HostWin64/Win64/Windows Kits/NETFXSDK` in that order. It selects an AutoSDK directory when `Include/um/mscoree.h` exists. UBT next looks for a `KitsInstallationFolder` for those same preferred versions. For each version, registry order is `HKCU\SOFTWARE`, `HKLM\SOFTWARE`, `HKCU\SOFTWARE\Wow6432Node`, then `HKLM\SOFTWARE\Wow6432Node`, under `Microsoft\Microsoft SDKs\NETFXSDK`. The fallback looks up the highest numeric subkey across these locations. A higher subkey with a missing value can hide a lower usable SDK. A newer AutoSDK directory outside the preferred list is ignored.

Doctor and plan inspect the selected SDK's readable, nonempty `mscoree.h`, `metahost.h` and x64 `mscoree.lib`. A usable compatible selection is reused without a grant. A stale selected root or a registration that can shadow the pinned pack needs operator correction before proceeding. Use an absolute `UE_SDKS_ROOT` and absolute registry paths. Investigate the paths and precedence reported by doctor under the account that runs UBT. A .NET Framework runtime registration and the bundled .NET 10 tooling do not provide these native SDK files. [Microsoft .NET Framework Developer Pack](https://learn.microsoft.com/dotnet/framework/install/guide-for-developers)

The elevated handoff verifies machine-wide registrations so an administrator's AutoSDK or HKCU settings cannot certify the standard worker's SDK. The subsequent standard stage verifies its own effective AutoSDK and registry selection before engine work. The administrator stage cannot certify another account's profile, environment, or file access. A worker with all machine prerequisites already usable under its standard account can run directly. If Build Tools still require an administrator stage, prepare a compatible machine-wide SDK or approve the pinned pack for that stage. Use standard-account doctor before and after the handoff and correct any account-specific override that shadows the machine SDK.

The machine probes use the existing Visual Studio layout search and Windows Kits registry evidence. For custom layouts, set `DARKHEPHY_MSVC_ROOT` to the absolute directory containing versioned `VC/Tools/MSVC` entries, or `DARKHEPHY_WINDOWS_SDK_ROOT` to the absolute Windows Kits `10` root. Rows report the observed file, version or corrective action and identify the prerequisite as machine or checkout. The checkout marker is the Win64 zlib static library supplied by GitDependencies. File presence samples preparation and leaves individual modules, the full dependency manifest, payload integrity, runtime DLL loading and toolchain selection to execution qualification.

The source recipe covers the serviced Visual Studio 2026 MSVC line used in BLD-03D and UE-02. It reads the compiler product version from `cl.exe`, accepting 14.50.35723 through 14.50.99999. Epic's checkout configuration bans builds of that line through 14.50.35722. UBT also lists other compiler families. Those families can be used through an externally prepared custom environment. The Windows SDK bounds are 10.0.22621.0 through 10.9.99999.0, from `Engine/Config/Windows/Windows_SDK.json`. The source recipe checks the bundled .NET 10 SDK and applicable .NET 10 frameworks, based on `GetDotnetPath.bat` and the UBT and UAT .NET targets. On the qualification workstation, BLD-03D and UE-02 used compiler 14.50.35739 in family folder 14.50.35717, Windows SDK 10.0.26100.0 and bundled .NET SDK 10.0.203. These values record past runs. Epic's `Setup.bat` also installs GameInput. The inspected headless operations have no demonstrated dependency on GameInput, so the recipe leaves it to project-specific qualification. [Prior source builds and packages](build-qualification.md#ue-59-source-matrix)

## Prepare the Microsoft offline layout

The recipe targets Visual Studio 2026 Build Tools Stable 18.11.1, build `18.11.12315.225`, with three explicit component IDs. The tested 18.11.4 catalog supplies compiler `14.50.35740` under the same component ID. The named C++ component and ATL match the suggestions in Epic's `Engine/Config/Windows/Windows_SDK.json` at the supported revision. Visual Studio Setup resolves and downloads their required dependencies, including shared setup and runtime packages. The layout requests no recommended workload or latest MSVC component. [Microsoft release history](https://learn.microsoft.com/visualstudio/releases/2026/release-history) · [Build Tools component catalog](https://learn.microsoft.com/visualstudio/install/workload-component-id-vs-build-tools?view=visualstudio)

| Component ID | Installed evidence |
| --- | --- |
| `Microsoft.VisualStudio.Component.VC.14.50.18.0.x86.x64` | MSVC family directory `14.50.35717`, x64 compiler product version `14.50.35739` and compiler banner `19.50.35739` |
| `Microsoft.VisualStudio.Component.VC.14.50.18.0.ATL` | The matching `atlmfc/include/atlbase.h` and x64 ATL library |
| `Microsoft.VisualStudio.Component.Windows11SDK.26100` | Windows Kits Include, Lib and bin directories at `10.0.26100.0`. The catalog package has its own servicing version. |

Use a networked Windows x64 layout-preparation machine with Python 3.12 or later and a new layout directory. From an elevated PowerShell, run the following from the Dark Hephy repository. This downloads and verifies a layout for reuse. Machine installation happens on the disposable worker in the later phase.

~~~powershell
python python/build/microsoft_toolchain_layout.py prepare C:/LayoutPreparation/UE59
~~~

The helper downloads the fixed Microsoft bootstrapper, checks its SHA-256, acquires the selected components in English, checks the catalog product, build and package identities, and invokes Microsoft's layout `--verify`. Review Microsoft's verification output and setup logs for missing or invalid files before approving the printed inventory SHA-256. Archive the verified directory and digest in operator-controlled storage. Microsoft limits layout verification to the latest servicing release within a minor version. If verification or acquisition of this fixed release becomes unavailable, use the previously verified layout and its independently retained digest, or qualify a new recipe revision. Preserve the layout files exactly as approved. [Microsoft layout creation and verification](https://learn.microsoft.com/visualstudio/install/create-a-network-installation-of-visual-studio)

On the disposable worker, copy the complete layout to local NTFS. Use separate directories for the layout and profile. Set the owner of both directory chains below the drive root and all their entries to Administrators or SYSTEM. Grant only these two principals write access and give the standard worker read and execute access. Preserve file contents during transfer. Generate the profile under the administrator worker using PowerShell 7, with the digest from the preparation record.

~~~powershell
$approved = Read-Host 'Approved layout SHA-256 from the preparation record'
$profile = python python/build/microsoft_toolchain_layout.py profile D:/WorkerPayloads/UE59 --approved-layout $approved
if ($LASTEXITCODE -ne 0) { throw 'Profile generation failed' }

$profile | Set-Content -Encoding utf8NoBOM D:/WorkerConfig/ue59.json
~~~

The generated recipes have separate grants for `msvc` and `windows_sdk` and share one executable, complete layout digest and fixed invocation. The arguments select the dedicated `Microsoft Visual Studio/18/DH-UE59-BuildTools` instance, local channel manifest and explicit component IDs with `--noWeb --quiet --wait --norestart`. Neither the project nor its pipeline inputs can supply those arguments. The profile generator checks the worker's Build Tools instances. A different edition, major version, or channel can coexist. Microsoft allows one Build Tools instance per major version, edition and channel. The generator rejects a conflicting Stable 2026 Build Tools instance or an occupied install path. [Microsoft install parameters](https://learn.microsoft.com/visualstudio/install/use-command-line-parameters-to-install-visual-studio) · [Side-by-side installations](https://learn.microsoft.com/visualstudio/install/install-visual-studio-versions-side-by-side)

### Stage the pinned .NET Framework SDK installer

Acquire the English offline .NET Framework 4.8 Developer Pack (`ndp48-devpack-enu.exe`) used in PROV-07. Verify its Microsoft Authenticode signature and the SHA-256 `b37882cda5610b291b2a984e4c2270f67a448f79d6b1f78337736c95b35c5a7f`. Stage the executable in its own protected directory on the worker under the same ownership and access rules as the Build Tools payload. This installer has an independent `netfx_sdk` grant and uses `/install /quiet /norestart`. Its expected UBT registry version is `4.8`. The Developer Pack release reported in the PROV-07 evidence is `4.8.03928`. [Microsoft Developer Pack download](https://dotnet.microsoft.com/en-us/download/dotnet-framework/thank-you/net48-developer-pack-offline-installer) · [PROV-07 evidence](provisioning-acceptance.md)

Use the [sample SDK profile](../examples/ci/ue59-source/netfx-worker-profile.json) when the worker already has a compatible compiler and Windows SDK. When both payloads are needed, use `--netfx-developer-pack D:/WorkerPayloads/NetFx48/ndp48-devpack-enu.exe` on the `profile` command above to generate the three grants in one profile. Stage the pack alongside the Build Tools directory, outside the approved Build Tools layout tree. Use the same protected profile and workflow at both stages. Preview `build_editor` to check that the SDK and any missing Build Tools are covered before starting the elevated stage.

## Preview a managed machine install

Use the [source CI definition](../examples/ci/ue59-source/Build.dh) with a disposable copy of the checked-in `fixtures/unreal/HarborGame` directory in the same workspace. The definition includes Editor, Game, Client and Server workflows with a leading `setup` step. Start with `build_editor` when the baseline lacks the VC++ runtime. Its machine phase can provision MSVC, the Windows SDK and the .NET Framework SDK from the approved profile. Re-probe the runtime under the standard worker account before scheduling packages. From that workspace, use the generated profile to preview it. Existing schema 1 profiles can omit `managedInstall` and keep their `prepare` grants for worker-local custom dependencies.

Each managed recipe covers one of `msvc`, `windows_sdk`, `netfx_sdk` or `unreal_vc_runtime`. A grant must match the recipe name, revision, platform and component. For each missing requirement, exactly one compatible recipe may have a matching grant. A satisfied prerequisite needs no grant. Use a readable absolute path on local NTFS for the pinned executable. Checkout actions remain scoped to the engine checkout. If checkout setup needs to build the editor or ShaderCompileWorker, the plan includes the machine prerequisites for those actions.

~~~powershell
$env:DARKHEPHY_PROFILE = 'D:/WorkerConfig/ue59.json'
darkhephy doctor build_editor --engine 'D:/WorkerEngines/UE-5.9.0'
darkhephy plan build_editor --engine 'D:/WorkerEngines/UE-5.9.0' --json
~~~

With the verified payload in place, previews mark each missing component as preparable. This excerpt shows an SDK action when only that component is missing. The actual action also includes the executable and layout digests.

~~~json
{
  "action": "install_machine_prerequisite",
  "recipe": "ue59-windows_sdk",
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

Use two identities on the same Windows x64 worker. The administrator stage calls the installed Dark Hephy executable directly. The standard stage has write access to the selected checkout, project and output. Give both stages read access to the same immutable definition revision and its imported modules, staged operator profile and explicit engine root. Resolve the workflow name and public inputs once in trusted CI orchestration. Pass captured public values with `--input NAME=VALUE` and keep secret bindings in the operator profile. Use the same argument list for both stages, including absolute `--file` and `--engine` paths.

~~~powershell
# Render one argument list from the immutable job parameters.
$darkhephy = 'D:/WorkerTools/DarkHephy/darkhephy.exe'
$workflow = 'build_editor'
$common = @($workflow, '--file', 'D:/WorkerJobs/Harbor/Build.dh',
            '--engine', 'D:/WorkerEngines/UE-5.9.0', '--input', 'configuration=development')
$env:DARKHEPHY_PROFILE = 'D:/WorkerConfig/ue59.json'

# Administrator stage on the selected worker.
& $darkhephy run @common --managed-setup-only
exit $LASTEXITCODE
~~~

~~~powershell
# Standard stage on the same worker, scheduled only after the administrator stage exits 0.
# $darkhephy, $common and DARKHEPHY_PROFILE come from the same job parameters.
& $darkhephy run @common --out 'D:/WorkerJobs/HarborResults/build-editor'
exit $LASTEXITCODE
~~~

Use a new output directory for each run and retain both stages' exit status and console log. Pin the same Dark Hephy version, definition commit, imported modules and public arguments across stages. The machine phase rechecks the selected source and final prerequisite state before returning success. The standard phase plans and verifies against its own fresh observations. An installer exit code or a previous log alone cannot establish readiness. A changed or unsupported source revision stops the workflow. A compatible prepared worker can use the standard phase directly. A workflow without `setup` requires an externally prepared environment.

Checkout actions use GitDependencies directly, then prepare UBT, AutomationTool and any missing native helpers required by the selected capabilities. Dark Hephy inspects the source identity and requirements throughout preparation and checks tool and target readiness before engine work. A failed action or missing product stops dependent actions. A prepared checkout reuses its tools. Standard-worker runs retain `environment.json` and per-action logs and receipts when checkout preparation runs.

| Baseline | Expected action |
| --- | --- |
| Neither pin present, with no other compatible compiler or SDK | The first component launches Build Tools once. Dark Hephy re-probes the second component at the approved version. If it is absent or different, the phase fails without launching the shared payload again. |
| One component already satisfies inspection | Only the missing component requests an install. The shared layout still asks Setup for the full component set, and Setup handles installed components and dependencies. |
| Both components satisfy inspection | The same machine command exits zero and launches zero installers. |
| The dedicated pinned Build Tools instance exists after a partial install | Inspect the machine and Microsoft's logs first. If a component remains missing and requires adding it to that instance, generate a new operator-approved profile with `profile --modify` and the same approved layout digest. The helper checks the existing instance path and version. |

Source compatibility inspection accepts the documented compiler and SDK ranges. A compatible preexisting version can satisfy preparation. For an exact reproducibility run, record the paths and versions and check UBT's selection separately. Use exact compiler and SDK project pins on a coexisting worker when required.

The flag requires a supported source environment and a leading `setup`. This invocation performs only machine actions. Checkout setup, custom dependency preparation, project and Unreal processes, run products and publishing run in the separate standard worker invocation. A phase whose machine requirements are already satisfied returns 0 without launching an installer. The CLI uses the elevated worker's existing token and launches the approved executable directly through Windows. The operator provides the quiet and no-restart switches supported by the chosen executable. [Win32 process creation](https://learn.microsoft.com/windows/win32/api/processthreadsapi/nf-processthreadsapi-createprocessw)

For the Editor, Client and Server qualification, use the [unattended CI handoff](ci.md#source-build-on-a-disposable-windows-worker). After the Editor build, generate the fixture maps in the standard session using the selected editor and the checked-in map generator. Run ordinary Client and Server packages using separate new output directories. Compare the launched binary under each role's stage and archive, and retain the target receipt and all four UAT phase outcomes. [Map generation](unreal-fixture-reproduction.md#win64-launcher-execution) · [Source package evidence](build-qualification.md#ue-02-clean-source-checkout)

### Supported installer inputs

- Win32 x86 and x64 PE `.exe` files on a native Win64 worker. The application must accept Windows CRT-compatible argument quoting. Empty strings, spaces, quotes and backslashes are passed as literal argument data. The profile's argument array is authoritative.
- A self-contained offline executable, or a self-contained offline layout rooted at the executable's parent directory. The executable's SHA-256 must match its profile pin. The Microsoft recipe also sets `layoutSha256`, which binds all relative paths, including directories, and every file's size and SHA-256. Dark Hephy checks it in preview and again under input locks before launch. Dark Hephy checks that the profile and layout are inside administrator-owned directory chains below the drive root on fixed local NTFS. It rejects reparse points and hard-linked files, checks ownership and DACLs and holds read-only locks on the existing layout through execution. A layout can contain up to 8,192 entries. A standard worker may have read access to the profile and staged files. Place the profile and payload in separate protected directories and keep both outside the checkout. Prefer a dedicated administrator identity for the install worker.
- Quiet executables that honor the no-restart arguments, finish all install work within 45 minutes and keep their installer children in the Windows job. This revision supports local, contained process trees and an environment limited to Windows system paths and protected temporary storage. Shell scripts, direct MSI/MSP invocation, network bootstrappers, external layout directories and recipes requiring deferred or out-of-job execution are outside this contract. The operator's review must cover child executables, installer behavior, argument paths and side effects. The job supervises the approved process tree. Its processes have the administrator worker's access to the machine. [Windows Job Objects](https://learn.microsoft.com/en-us/windows/win32/procthread/job-objects)

An example on fixed local NTFS is `D:\WorkerPayloads\26100\sdksetup.exe`, with `D:\WorkerPayloads`, `26100` and all of its entries owned by the built-in Administrators group or SYSTEM. Only these two principals may have effective write grants on managed inputs. The worker retains the first 8 KiB of combined stdout and stderr as printable diagnostics. Protect console logs as operator data.

### Outcomes and continuation

The machine phase emits one JSON record per attempted action. Records identify the recipe and component and carry the outcome, the installer exit code when available, verification evidence for successful actions, and bounded diagnostics. A run stopped by the recovery record emits a machine-scoped `managed_machine_recovery` record, including the recovery state and any retained restart exit code.

| Outcome | CLI status and operator action |
| --- | --- |
| `installed` or `reused` | The installer exited 0 and inspection verified the approved version, or fresh inspection found a satisfied prerequisite and no launch was needed. The complete machine phase must exit 0 before the standard phase starts. |
| `restart_required` | Exit 4. The installer returned 3010 or 1641, or the previous worker stopped before the installer outcome was known. Have CI or the operator restart Windows on this worker. Rerun doctor and the covering machine phase after Windows restarts. |
| `failed` | Exit 3. Correct the policy, authority, version or installer problem shown. After an installer ran, inspect the worker and installer logs for partial changes before retrying. |
| `cancelled` | Exit 3. Waiting is cancellable. An in-flight cancellation stops the installer job tree. Check the worker for partial changes before retrying. |
| `interrupted` | Exit 3 when the current run cannot confirm a stopped tree or determine the installer result. A subsequent administrator phase on the same boot returns 4. |

One machine-wide Windows lock covers the administrator phase across accounts, sessions, profiles and checkouts. Waiters recheck the current source, requirements, protected profile and pinned inputs after acquiring ownership. A shared installer runs once per phase, and each component it supplies is verified independently. A retry after a known failure or cancellation can reuse prerequisites that current probes verify and requests only the ones still missing. If vendor Setup left a partial instance, follow the `profile --modify` guidance above.

The 64-bit worker stores a single recovery value in `HKLM\SOFTWARE\DarkHephy.ManagedMachine.v1`. Administrators and SYSTEM can write it, and the standard worker reads it. The value holds the recovery state, Windows boot identity, covered component set and applicable restart code. Dark Hephy commits it before launching the installer and updates it after the tree stops. The value is cleared after a covering administrator phase re-probes and verifies its source and all recorded prerequisites. No authorization, profile path, installer arguments or diagnostics are stored there. An invalid, unreadable or conflicting record blocks execution. Quarantine and inspect that worker, recover a known-good worker image if the state cannot be established, and requalify it before returning it to the pool.

Recovery records written by 0.5.0 include the OS loader's boot sequence so a full Restart can be recognized when Windows retains the boot environment GUID. The earlier record format has only the GUID. If an earlier pending install still cannot establish a boot boundary, quarantine the worker and recover it using a known-good image. [Windows boot sequence field](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/ntddk/ns-ntddk-kuser_shared_data)

The standard source phase stops while recovery is outstanding, even if files appear installed or the active profile changes. A known pending restart returns 4 on the same boot. A record from an active or interrupted install blocks the standard phase with exit 3 and directs the operator to the administrator phase. After a full restart, the standard phase still requires successful administrator re-verification. Use Windows **Restart**. A new process, session or Fast Startup resume cannot establish the required boot boundary. Check, plan and doctor remain read-only, and their observations can show satisfied files while execution is blocked. [Windows Installer exit codes](https://learn.microsoft.com/en-us/windows/win32/msi/error-codes) · [Registry durability](https://learn.microsoft.com/en-us/windows/win32/api/winreg/nf-winreg-regflushkey)

### Controlled qualification

The native provisioning suites uses a harmless installer executable. It launches a child, exits before the child, and has the child write headers and version metadata to a disposable test directory. The independent dependency probe reads those files. The standard-worker tests cover job completion, bounded diagnostics, literal arguments, a denied grant, changed arguments and payload, reuse, success without the component, nonzero and restart exit codes, and cancellation of the remaining child tree. The CLI contract exercises read-only plan and doctor, an insufficient worker token, a machine-only invocation with an already satisfied environment, and downstream nonexecution. No actual MSVC or Windows SDK installer is part of this fixture.

PROV-06 adds standard-token tests with independent Windows processes using a test-named mutex and disposable installer files. They exercise contention, cancellation during a lock wait, verified reuse, partial retries, and job child termination after abrupt worker exit. The recovery tests exercise the Windows boot-identity query and simulate a changed boot identifier, including the refusal to proceed after a resume. The CLI contract covers stopping before engine work. The protected machine registry write path, cross-session contention and a real reboot are disposable-worker qualification cases for PROV-07.

To reproduce the standard-worker check from Developer PowerShell, run the native test and the selected CLI contract.

~~~powershell
$env:DARKHEPHY_UNTRUSTED_FIXTURE = 'must-not-inherit'
vstest.console.exe out/windows-x64/Release/provisioning_test.dll /Settings:build/tests.runsettings
$env:DARKHEPHY_BINARY = 'out/windows-x64/Release/darkhephy.exe'
python -m pytest python/tests/cli/test_cli_managed_source_install.py
~~~

PROV-08 exercises NetFx selection, missing and shadowed registrations, incomplete SDK files, the exact payload and grant checks, and post-install verification and reuse with controlled fixtures. The managed Developer Pack invocation, a cold combined install, and the standard-identity Editor and package builds are PROV-09 qualification cases.

The full elevated path is opt-in. On a disposable native Windows x64 VM, build the solution and stage the resulting `provisioning_fixture.exe` in a new protected directory below the drive root. From the already elevated worker PowerShell, set the absolute path to that protected fixture and run the native authority test.

~~~powershell
$env:DARKHEPHY_MANAGED_TEST_FIXTURE = 'C:/ManagedTestPayload/provisioning_fixture.exe'
vstest.console.exe out/windows-x64/Release/provisioning_test.dll /Tests:ManagedAuthorityBoundaryUsesTheActualWorkerToken,ManagedRestartRecordSurvivesAnEarlyRerunOnAnOptInDisposableWorker /Settings:build/tests.runsettings
~~~

The tests compare the staged and built fixture digests before administrator execution. The restart test exercises the protected recovery value, refuses an early rerun, and simulates a full restart by changing the recorded boot identity. Use a clean disposable guest and restore its snapshot after the run.

Local qualification used the standard workstation token with MSBuild 18.11 and the v145 toolset. Release code analysis and formatting checks passed, with 113 native tests passed and pytest reporting 457 passed and 48 skipped. It exercised the production argument, process-tree, policy recheck and verification code with disposable fixture files, plus the CLI authority denial and read-only contracts. A disposable elevated worker was unavailable. The full protected-layout launch and real toolchain installers remain unqualified.

## Qualify the Microsoft recipe on a disposable worker

1. Snapshot the worker before first use. Record the Windows build, the approved executable and layout SHA-256 values, the engine Git HEAD and worker identities. Inventory Visual Studio instances with `vswhere -all -products '*'` if available, and use the checkout's named doctor to record the missing `msvc` and `windows_sdk` observations. Record the absence of the expected family and SDK directories independently. A base image that already satisfies the source ranges qualifies for a warm or coexistence check.
2. Capture the cold `--managed-setup-only` JSON lines and exit status. Expect one `installed` result and, when both requirements were missing, one `reused` result for the other component, with the approved versions and independently observed paths. Follow the reboot rule if required. Retain Microsoft's compact setup log excerpts with the result. Check the matching ATL header and library under `atlmfc` in the observed MSVC family.
3. Open a new standard-worker shell. Capture a second doctor report and verify the MSVC compiler, linker, CRT header and library, and the SDK headers, x64 libraries and resource compiler via the shared prerequisite probe. Build `build_game` on the disposable workspace, capturing the command's stdout and exit status. UBT must report compiler `14.50.35739`, a toolchain path ending in `VC\Tools\MSVC\14.50.35717`, and Windows SDK `10.0.26100.0` from the worker's Windows Kits root. Retain that line, the Win64 Game Development `HarborGame.target` receipt, and the built executable's SHA-256. The receipt must identify UE 5.9.0 CL 0, the HarborGame Game target and x64. A real compiled target and receipt are required for this check.
4. Repeat the exact administrator machine command with the same engine, definition and profile. Capture the zero exit and `Managed machine prerequisites are already satisfied.` output. Verify there are zero installer-attempt records and no new Microsoft setup run. Reset the VM between baseline cases. Keep compact evidence and the approved layout cache, and discard disposable build products.

On a worker with multiple compatible toolchains, put exact selections in the disposable HarborGame project's `Saved/UnrealBuildTool/BuildConfiguration.xml` if the qualification requires them. The unmodified project on the empty baseline exercises Epic's default selection. [Prior UBT selection and receipt](unreal-fixture-reproduction.md#bld-03d-source-compilation)

~~~xml
<?xml version="1.0" encoding="utf-8"?>
<Configuration xmlns="https://www.unrealengine.com/BuildConfiguration">
  <WindowsPlatform>
    <Compiler>VisualStudio2026</Compiler>
    <CompilerVersion>14.50.35739</CompilerVersion>
    <WindowsSdkVersion>10.0.26100.0</WindowsSdkVersion>
  </WindowsPlatform>
</Configuration>
~~~

The PROV-04 local checks used deterministic installers and a preinstalled workstation. The fixed 18.11.1 bootstrapper matched its pinned SHA-256 and had a valid Microsoft signature. An acquisition run on the disposable Hyper-V guest observed compiler package `14.50.35739` and SDK package `10.0.26100.18`. Microsoft's layout verifier returned zero. Cold vendor launch, installed component checks, the post-install UBT build and the vendor warm rerun are separate qualification gates.

## Read-only workstation verification

Named doctor and plan returned ready for HarborGame Client Development build and package, and for validation, on the local source checkout. The build, package and validation reports contained 7, 15 and 3 satisfied prerequisites respectively. Inspection observed the bundled Core and Desktop runtimes at 10.0.7 and the machine's VC++ runtime at 14.51.36247. The project paths and timestamps, Git HEAD and tracked status, and sampled engine product hashes and timestamps matched before and after the probes.

With source recipe 2, read-only doctor and plan returned ready for the HarborGame Editor build and Client package, and reported `netfx_sdk` as reused from the existing `4.8` HKLM 32-bit registration. The Game build returned ready without a `netfx_sdk` row. The Unreal checkout status and hashes of `Build.version`, `SwarmInterface.Build.cs` and `MicrosoftPlatformSDK.cs` matched before and after these probes.

## Fresh-worker baseline

Use a resettable Windows x64 VM or an ephemeral Windows x64 CI agent. Start from a snapshot or image with the following baseline.

- A supported Windows x64 installation with normal Windows updates and Git. Inventory existing .NET Framework SDK registrations. Use a baseline without a usable registration when qualifying a cold Developer Pack install.
- A released or separately built x64 Dark Hephy executable that contains source recipe version 2.
- A dedicated worker identity with access to the project, its own writable checkout and scratch paths, and approved access to Epic's licensed Git checkout and dependency payloads. Use the operator's approved Microsoft payload source for later toolchain qualification.
- Begin with the target MSVC toolset and Windows SDK absent. Record preexisting runtimes, including any VC++ Redistributable supplied by the base image. Leave generated Unreal products and GitDependencies payloads absent for the initial checkout probe.
- Record the Windows image, checkout revision, worker permissions, toolchain and SDK evidence before and after the later qualification and reset the worker between runs.

The repository configures a preprovisioned GitHub Actions `windows-2025-vs2026` runner for Dark Hephy's own build and test jobs. The engine CI examples declare operator-provided workers. The checked-in configuration identifies no disposable worker with the baseline and approved Epic access above. For the fresh-worker run, inventory the guest and record the result of each gate in the [Cold-worker acceptance procedure](provisioning-acceptance.md#milestone-6-phase-a). PROV-01 uses disposable fixtures and read-only inspection of the existing development checkout. A successful inspection establishes the reported prerequisite evidence. Fresh-machine provisioning and the toolchain that UBT selects require separate execution evidence.

ADP-04 passes selected capabilities, target platform and source Editor requirements into the Unreal recipe
resolver. Windows probes report versions and observed tools to CORE-06 readiness. Fixture verification covers
the pinned recipe and read-only observations. Requalify the live MSVC, Windows SDK, and .NET prerequisites
with the pinned source engine before release.
