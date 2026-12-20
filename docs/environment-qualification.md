# Build environment qualification

The observations below were recorded with format 1 definitions. The current reproduction test generates a format 2 definition from the shipped CI sample.

ENV-08 exercised the ENV-01 through ENV-07 implementation from 0.1.21 on a Windows x64 host with the installed Epic Launcher builds below. Dark Hephy was built with Visual Studio 2026 MSBuild and MSVC v145. The fixtures used separate game and dependency roots and disposable grants and payloads. Unreal, MSVC and the Windows SDK were already installed.

Current read-only probes use 5.9.0 final CL and BuildId 61469031 for the 5.9 recipe. The Preview 2 rows below record historical execution. [Current environment pins](unreal-package-qualification.md#versioned-default-environment)

## Recipe resolution and host inspection

The native environment suite resolved recipe version 1 for every exact identity. It exercised capability selection and inheritance, and rejected unsupported identities and host/target pairs. Offline `check` binds custom selections and pins while treating `engine.default` as symbolic. The CLI checks the installed identity when resolving inherited Unreal requirements for named doctor or planning. The plan-and-doctor matrix then exercised these scopes on every install.

| Workflow probe | Requirements reported |
| --- | --- |
| `validate`, `test` | Editor |
| `preflight` | Editor, AutomationTool, bundled .NET, MSVC and Windows SDK |
| Default and strict selected-scene `package` | Preflight requirements plus UnrealPak |
| Setup-only with the default environment | Empty requirement set |
| Custom inheritance, validation with or without setup | Editor plus the custom `studio_sdk` pin |

All required files were detected for the tested scopes. The Windows SDK pin and observation were `10.0.26100.0` on every row. The table records .NET SDK directories read on the host. The 5.8.4 and Preview 2 recipes allow any installed bundle version. The corresponding observed value establishes the tested installation's version.

| Epic Launcher build | Editor BuildId | MSVC family pin and detection | Bundled .NET observation | Actual ENV-08 runs | Local evidence under `out/` |
| --- | --- | --- | --- | --- | --- |
| 5.3.2 CL 29314046 | 27405482 | 14.36.32532 | 6.0.302 | Prepared validation | `env-r09pg7lx` |
| 5.4.4 CL 35576357 | 33043543 | 14.38.33130 | 6.0.302 | Prepared validation | `env-ahhdtvmo` |
| 5.5.4 CL 40574608 | 37670630 | 14.52.36815 | 8.0.300 | Prepared validation | `env-khpvpb4t` |
| 5.6.1 CL 44394996 | 43139311 | 14.52.36815 | 8.0.300 | Prepared validation | `env-rajge6ar` |
| 5.7.4 CL 51494982 | 47537391 | 14.44.35207 | 8.0.412 | Prepared validation | `env-gx8u7t4f` |
| 5.8.4 CL 58902052 | 55116800 | 14.50.35717 | 10.0.203 | Setup, repeat, prepared validation | `env-5906wdnl` |
| 5.9.0 Preview 2 CL 60738873 | 60738873 | 14.50.35717 | 10.0.203 | Setup, repeat, prepared validation | `env-pdvhhvv1` |

Each directory retains the exact install identity and root, CLI arguments, exit codes and console output under `cli/`, and environment receipts under `reports/`. The test verifies that doctor and plan leave the disposable definition, profile, staged files and dependency root unchanged. A missing custom SDK blocks the workflow without setup. With a matching grant, planning proposes staged activation and reports read and write paths.

## Execution and controls

Every row ran the real Unreal Data Validation commandlet on a minimal disposable project via the CI example. It verifies environment selection and launch, with a small fixture asset set. On 5.8.4 and 5.9 Preview 2 the first setup staged the missing SDK, verified it, and ran validation. Repeat setup reported no actions, and a third run verified the prepared SDK without setup. The Preview 2 fixture enables the installed Cascade plugin. In a control without Cascade, environment verification succeeded and validation failed on unregistered renderer variables. [Unreal package qualification](unreal-package-qualification.md)

| Change audited | Local control and observed behavior |
| --- | --- |
| ENV-01 and ENV-02 | Native resolver and language tests cover pin intersections, duplicate requirements, conflicts and inheritance provenance. Offline CLI tests cover selection, forward references, invalid pins and setup placement. |
| ENV-03 and ENV-04 | Native recipe and inspection tests plus the seven-install CLI matrix cover exact Unreal identity and selected capability scopes, inherited custom dependencies, and observations of installed, missing, incompatible and undetectable dependencies. |
| ENV-05 | JSON and text plan controls cover ready, preparable, blocked and unknown states, no-op actions, denied preparation and changes to pinned payloads. Preview snapshots confirm no fixture mutation or installer launch. |
| ENV-06 | Staged copy, pinned USTAR extraction and restricted unattended installer controls use temporary trees. The native suite verifies output before commit, rejects unsafe payloads, reaps cancelled installers and retries after failure. Independent processes targeting one destination converge on a single verified install. An abruptly exited worker leaves recoverable private staging. |
| ENV-07 | CLI controls cover verification-only, setup-only, prepared and initially missing workers through dependent work, and repeat no-op. Child probes check the selected tool and SDK paths. Revoked authorization, failed verification, installer failure and Ctrl+Break stop downstream execution. Legacy workflows retain offline plan output and omit the environment receipt during execution without setup. |

Jenkins and CircleCI PowerShell step bodies, the TeamCity command-line step and the Horde Spawn invocation were replayed locally against the example definition. All four returned 3 with a missing SDK and left no run directory. After external preparation, all returned 0 and wrote a verified receipt without preparation actions. The CircleCI YAML and Horde XML and JSON were parsed locally and the Horde agent and target bindings were checked. The logs are under `out/ci-contract-i5yiqwof`.

The representative 5.8.4 package replay under `out/q/cli-x2d7zjaa` used the legacy package workflow for backward compatibility. Both strict clean cooks verified 136 package IDs and 41 staged files, then booted the requested map. The two clean inventories agreed on package IDs and six staged file digests differed. The clean publication replayed to one receipt. Non-strict selection and strict contamination each observed 137 package IDs. Strict mode rejected the single injected map and preserved the QA store. The earlier attempt under `out/package-qualification/cli-4mi2a09k` reached a verified package and boot before hitting the Win32 path limit during publication. Keep the scratch and store paths short.

Local health checks passed with 64 native MSTest cases, 185 default pytest cases, seven opt-in environment cases and the representative 5.8.4 package case. MSVC code analysis continued to report the baseline C26859 warning at the publication branch's optional access. The default pytest run skipped opt-in qualification cases. The environment matrix and package replay used the dedicated runs described above.

## Qualification limits

Recipe resolution identifies audited pins. Inspection establishes presence and recorded versions. It does not establish which toolchain UnrealBuildTool selects for a particular project. Data Validation exercises the execution boundary and editor launch. The `test` and `preflight` entries above are dependency probes. Build, cook, stage, package inventories and boot on every exact engine build are recorded separately from ENV-08 in the [AUD-02 package qualification](unreal-package-qualification.md#relocated-install-results). As of 0.2.4, recipe version 2 checks the installed editor, AutomationTool and bundled .NET for validation and automation tests, matching the adapter's launch preflight. The table records the earlier ENV-08 observations under recipe version 1.

The Windows x64 preparation tests use local NTFS and controlled payloads. The operator supplies installed Unreal prerequisites and prepares any custom dependencies on other hosts outside Dark Hephy. Live CI service execution, server-side configuration validation and collection on remote agents remain unverified. The local CI controls exercise the command and report contracts. The installed Unreal tests cover this Windows host and the exact builds shown above.

## Reproduce

Build the Release CLI and set the seven `DARKHEPHY_QUALIFY_UE*` roots from the [AUD-02 reproduction guide](unreal-package-qualification.md#opt-in-cli-reproduction). Use a short, existing scratch directory and keep the real engine and toolchain installations in place.

~~~powershell
$env:DARKHEPHY_BINARY = (Resolve-Path out/windows-x64/Release/darkhephy.exe).Path
$env:DARKHEPHY_QUALIFICATION_OUT = (Resolve-Path out).Path
python -m pytest -s python/tests/unreal_qualification_checks/test_unreal_environment_cli.py -k environment
~~~

Run the native MSTest suites and the Python contracts under `python/` for the disposable worker controls. Use a console session on Windows to include the CLI Ctrl+Break case. [Native development checks](native-development.md#development-checks)
