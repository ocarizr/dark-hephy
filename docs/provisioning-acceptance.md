# Provisioning acceptance

## Milestone 6 Phase A

PROV-09 uses a fresh disposable Windows x64 clone to qualify the pinned UE 5.9.0 source workflow with managed provisioning for both the Microsoft Build Tools layout and the .NET Framework 4.8 Developer Pack.

### December 13 qualification

**Verdict.** Phase A passed. The controller completed the cold-to-package sequence with a single Dark Hephy 0.5.2 Release candidate. The exported checkpoint started as a disposable clone with a new VM ID and two independently verified disk chains. Guest administrator access was established before the cold inventory.

| Evidence | Result |
| --- | --- |
| Candidate | Dark Hephy 0.5.2 Release, built with the v145 toolset from tree `d7d6603636630739d6137a29f0aa71651639d493` based on `39e2f02a4fdb0ea8e6b08f04b7afe5c4784cb1cc`. The executable SHA-256 was `3d21c791c88057e3ed8a50c106c96911ebc0cb769ec5fbf919ee5d0f9529b6b2`. |
| Host and clone | Started an independent Hyper-V clone from `PR49-VerifiedColdBaseline`. Windows build 26300 had the pinned UE revision at CL 0, with no compiler family, Windows SDK, .NET Framework SDK, or sampled checkout tools. Standard doctor and plan exited 0. Standard execution, missing grants and a changed layout each returned 3. The project and checkout fingerprints matched, and both audited vendor launch counts were zero. |
| Managed install and independent probe | The administrator phase exited 0. Security events counted one Build Tools launch and one Developer Pack launch. Dark Hephy installed MSVC 14.50.35739 and .NET Framework SDK 4.8.0, then verified Windows SDK 10.0.26100. A new standard session passed the prerequisite probe and selected SDK 4.8 through the 32-bit HKLM registration. |
| Recovery fixture on the same clone | Concurrent restart-required attempts converged on one fixture installer launch. A separate interruption terminated the fixture child. Windows boot sequence advanced from 7 to 8 and from 8 to 9. Standard execution was blocked before the covering administrator phase exited 0 after each restart. Both Microsoft installers had already exited 0. |
| Standard checkout and Editor | GitDependencies and UBT preparation succeeded. The Win64 Development `HarborGameEditor` build completed 2,191 actions and verified three project and plugin binaries. UBT selected compiler 14.50.35739 from family 14.50.35717 and Windows SDK 10.0.26100.0. Its SwarmInterface compile and link response files reference the .NET Framework SDK 4.8 include and x64 library paths. The Editor generated the HarborGame fixture maps. |
| Ordinary Client and Server | The standard worker prepared the remaining checkout tools and completed both Win64 Development packages. Each receipt identified the exact HarborGame target, UE 5.9.0 CL 0 and x64. Each UAT log confirmed build, cook, stage and archive success. Postflight independently measured both binaries for each run. |
| Warm and prepared-worker runs | The warm machine phase exited 0 with zero audited launches for either installer. The standard Client rerun reused checkout tools. The setup-free Client run started under the standard account with a grant-free profile on the prepared worker. Both repeated Client runs verified the same native executable hash as the first Client run. |
| Local regression checks | Release build and code analysis passed. MSTest reported 128 passed. The full pytest rerun reported 465 passed and 48 skipped. Formatting, version validation and release-note rendering passed. These checks cover the local candidate and deterministic fixtures. |

The Editor receipt recorded BuildId `c7685dca-9bad-40eb-b8ac-60f62c48e69b` and SHA-256 `d5e591789c68ca8dd4f30448bdb6106bc9834d373e644362bbed6beb7cd767b7`.

| Run | Target | Native executable bytes | Matching stage and archive SHA-256 |
| --- | --- | ---: | --- |
| Cold Client | `HarborGameClient` | 223,240,704 | `d8e5ee6730e70decc5b1c19f23634a4fb8552ec822fd458aae88653c8548b44e` |
| Cold Server | `HarborGameServer` | 204,390,912 | `0e9fbd8aa0a1a96ffdaa312a3d4be0929dab3b70f40aadf4e8a660b216077a90` |
| Warm Client | `HarborGameClient` | 223,240,704 | `d8e5ee6730e70decc5b1c19f23634a4fb8552ec822fd458aae88653c8548b44e` |
| Prepared worker, setup omitted | `HarborGameClient` | 223,240,704 | `d8e5ee6730e70decc5b1c19f23634a4fb8552ec822fd458aae88653c8548b44e` |

The initial evidence collector stopped at a Windows path comparison after the last package exited 0. A separate read-only postflight normalized the engine path and verified the original receipts, host-captured UBT output, and stage and archive files. The controller and compact evidence are retained outside the checkout under `out/prov09`. The source checkpoint, original disks and previous qualification evidence were preserved.

### Reproduce the unattended source qualification

1. Clone the approved pre-install checkpoint with a new VM ID and an independent disk chain. Preserve the original disks, checkpoint and reusable dependency cache. Allow capacity for the export, clone, Unreal compilation and package outputs. Record the source and clone identities, the exact candidate source tree and executable SHA-256, the Epic revision and changelist, and the approved payload and profile digests. Inventory the compiler, Windows SDK, .NET Framework SDK and generated checkout tools before execution. The cold run requires those components and tools to be absent.
2. Use the checked-in [fixture materializer](unreal-fixture-reproduction.md#prov-09-cold-source-qualification) and the [CI phase script](ci.md#source-build-on-a-disposable-windows-worker). Generate a protected profile for the approved offline Build Tools layout and the pinned Developer Pack. The profile grants `msvc`, `windows_sdk` and `netfx_sdk` separately. Stage the same immutable inputs for both Windows identities.
3. Under the standard token, run `Doctor` and `Plan` for `build_editor`. Require the missing rows to be preparable. Attempt standard execution before the machine phase and exercise an administrator invocation without grants and with a changed layout. Compare project and checkout inventories and verify zero audited launches of either named vendor executable. Use a disposable layout or remove the test marker and verify the original approved digest before the vendor run.
4. Run the administrator `Machine` phase for `build_editor`. Capture separate Security event 4688 counts for the two approved executable paths. The shared Build Tools layout should launch once for MSVC and the Windows SDK and the Developer Pack should launch once for the .NET Framework SDK. Record machine action outcomes and run doctor again in a new standard session. Verify the selected registrations and paths under the worker identity before compiling anything.
5. Exercise managed recovery on the disposable guest. If the vendor run returns exit 4, verify the same-boot block, restart Windows and verify the standard stage is still blocked until the covering administrator phase succeeds. Use a protected harmless installer fixture to exercise deterministic restart or interruption and label its receipts separately from the vendor install. Record the actual guest boot change and the first successful standard continuation.
6. Start `build_editor` under the standard token. Retain the named Editor target receipt, checkout action receipts and UBT's compiler and Windows SDK selection. Compare the effective .NET Framework SDK doctor row with UBT's SwarmInterface compile or link inputs. Generate the fixture maps with that Editor and run `package_client` and `package_server` serially in new directories.
7. Require the ordinary Win64 Development target receipts to identify `HarborGameClient` and `HarborGameServer` for UE 5.9.0 CL 0. Require successful build, cook, stage and archive records. Independently hash the staged and archived native executable for each role and verify equal byte counts and SHA-256 before retaining the receipts.
8. Repeat the machine phase with process auditing and require zero launches for both executables. Repeat a standard package to prove checkout reuse. Run `package_client_external` with a profile containing no managed grants and start directly under the standard token on the prepared guest. Retain compact evidence outside the guest and clean only disposable outputs once it is verified.

## Milestone 5

PROV-07 covers a disposable Windows x64 worker and the UE 5.9.0 source recipe at Epic revision `3eff67728f3af055923319b71972e86b39cc77bd`, CL 0. Use the [operator guide](unreal-source-prerequisites.md) to prepare the approved layout and the [CI phase script](ci.md#source-build-on-a-disposable-windows-worker) for the handoff.

**Verdict.** Milestone 5 passed for 0.5.0 with the .NET Framework SDK as a worker-image prerequisite. The cold toolchain install and the completed build, package, and recovery runs took place on the same disposable clone across two executable revisions.

### Reviewed contracts

| Work item | Contract exercised by qualification |
| --- | --- |
| PROV-01 · Source environment | `engine.default` identifies the exact Git checkout before generated tools exist. Named `doctor` and `plan` distinguish machine requirements from checkout requirements and leave project and checkout products untouched. |
| PROV-02 · Managed preview | A leading `setup` exposes an install action only for a missing supported component covered by a matching operator recipe and grant. Plan records the executable and layout digests, version and required authority. |
| PROV-03 · Machine execution | The elevated `--managed-setup-only` phase rechecks protected local inputs, confines the installer process tree and verifies observed versions. It leaves project work and run artifacts to the standard phase. |
| PROV-04 · Microsoft recipe | The approved offline Build Tools 18.11.1 layout supplies MSVC, ATL and the Windows SDK. The shared payload launches once when both compiler and SDK are missing. UBT selection is measured independently of install inspection. |
| PROV-05 · Source lifecycle | The standard worker uses checkout-local tools, builds HarborGame Editor and produces ordinary named Client and Server packages. An externally prepared worker can run an eligible workflow without `setup`. |
| PROV-06 · Recovery | The machine mutex serializes installers. The recovery record blocks standard execution through a pending or interrupted install. After a full Windows restart, a covering administrator phase must verify prerequisites before work resumes. |

### Run identity

The qualification host exported `PR49-VerifiedColdBaseline` from the designated Hyper-V VM, imported it as `DarkHephy-PROV07-Qualification` with a new VM ID, and verified that the clone's attached disk chains were independent. The original VM and its checkpoints were preserved. The clone reused the approved protected Microsoft layout, pinned Epic checkout and a copied GitDependencies cache. PR49 installer, UBT and binary results are historical evidence. The PROV-07 receipts identify the new runs separately.

| Input | Observed identity |
| --- | --- |
| Windows guest | Windows 11 x64 build 26300 |
| Source revision used to build the qualification CLI | `baebec9e833077397a36ab72bda4518389a5b9da` |
| Qualification CLI SHA-256 | `1dab915d3bb71d82ead4aaa0512c272efc55ac73eb5540f8c28fc1e7937ee8a8` |
| Microsoft bootstrapper SHA-256 | `3b21743cfbd0458e7f4dba87981fb8b99602a974c7439b857878cfa3e9fba5f2` |
| Microsoft full-layout SHA-256 | `24c0c034f0052dd280e9cb43a2d0308f919179b26e33a5b59a5cbb71bbc053e5` |
| Cold approved profile SHA-256 | `32c0071af01b6508e701f80fe42ab6ae82281b2d82879be1d69b1e8305a72a25` |

### Mandatory gates

Qualification requires every row to pass on the documented scope. Controlled installer evidence may cover restart and interruption when the vendor installer exits normally. Use a guest restart and fresh verification for those controls.

| Gate | Evidence to retain |
| --- | --- |
| Cold guest inventory | Distinct clone and source VM IDs, checkpoint identity, exact Epic HEAD and CL, no expected compiler family or SDK, and no generated UBT, AutomationTool, Editor, ShaderCompileWorker, UnrealPak or bootstrap helper. |
| Read-only preflight and denial | Standard `doctor` and `plan` JSON, stable checkout and project inventory, rejected standard-token installation, rejected missing grant and rejected modified layout. Verify no installer process launch and no dependent output. |
| Cold vendor install and fresh probe | Administrator installer JSON, one audited bootstrapper launch, fresh standard-worker compiler and SDK observations, and vendor logs. The standard phase uses the same protected definition, profile, explicit engine and typed inputs. |
| Checkout and Editor | Checkout setup receipts and UBT output with selected compiler and SDK, successful Win64 Development `HarborGameEditor` receipt at UE 5.9.0 CL 0, and nonempty project products. |
| Ordinary Client and Server | Separate package results, correct Win64 Development Client and Server target receipts at UE 5.9.0 CL 0, all UAT phase outcomes, and equal byte counts and SHA-256 digests for each role's staged and archived executable. |
| Warm and externally prepared | Same machine phase exits 0 with zero installer launches. Warm standard run reuses checkout products. A separate standard run with `setup` omitted verifies the prepared environment and produces the expected package. |
| Contention, cancellation and interruption | Jobs converge on the verified state or common pending recovery with one installer launch. Check child termination, locks, recovery status and continuation after cancelling or stopping a worker process. |
| Restart-required recovery | Fixture or vendor exit 3010/1641 yields CLI exit 4. Verify same-boot administrator and standard blocks, record the changed guest boot time after Restart, require administrator verification and observe successful standard-worker continuation. |

### December 13 cold run

The first run reached UBT but stopped before compiling HarborGame Editor. Both the 64-bit and 32-bit `NETFXSDK` registry locations were absent. UBT's `SwarmInterface` rules require a .NET Framework SDK independently of the bundled .NET 10 tools and the approved MSVC/Windows SDK offline layout. The operator guide documents the required baseline. The .NET Framework SDK is a worker-image prerequisite. The operator supplied it before retrying the Editor and package workflows on the same clone.

| Gate | Observed result |
| --- | --- |
| Cold guest inventory | Passed live. The cloned Windows worker lacked the pinned compiler family, SDK and six sampled generated Unreal tools. The engine HEAD matched the pinned revision. |
| Read-only and blocked inputs | Passed live for the Editor pipeline. Standard doctor and plan exited 0 with preparable rows. Checkout and project fingerprints matched. Standard install authority, missing grants and a changed layout digest each failed with exit 3, with zero audited vendor launches and no dependent outputs. The first package preflight also reported the absent VC++ runtime before effects. |
| Vendor install and re-probe | Passed live. The administrator phase exited 0 with one audited launch. MSVC 14.50.35739 was installed and SDK 10.0.26100.0 was independently observed and reused. The new standard session found the compiler and SDK, and the file inventory confirmed the linker, CRT and ATL files. The vendor layout also supplied the VC++ runtime. |
| Checkout and Editor | GitDependencies and BuildUBT exited 0 and produced the verified checkout state. UBT reached HarborGameEditor target rules and stopped with `Could not find NetFxSDK install dir`. The original run has no successful Editor receipt or qualifying UBT selection line. |
| Ordinary Client and Server | The original cold run stopped before packaging. |
| Warm and externally prepared | The original cold run stopped before these cases. |
| Contention and restart | A protected fixture on the clone returned 3010. Two processes returned exit 4 with one installer action and one shared recovery result. Both Windows identities were blocked on the same boot. After a full guest Restart, build 0.4.6 still returned 4 because the kernel boot environment GUID matched the saved GUID. The regression fix records and checks the separate Windows boot sequence. |
| Cancellation and interruption | The workstation's controlled tests exercised cancellation, child termination, retries and independent-process contention. These results establish fixture coverage. |

### Recovery retest

The 0.4.7 executable was built from `4c69efad209601164ddc5c3731069ca955d08ff1`. Its SHA-256 was `b328c047653827db74941515d5102141e87b09f433ffc1580757f1a012b9369f`. The original definition, layout, engine revision and profile pins were unchanged. The controller exported the synthetic 0.4.6 recovery record before clearing it on the disposable clone and starting the fixture again.

| Case | Observed result on the clone |
| --- | --- |
| Concurrent restart-required fixture | Two administrator processes returned 4, with one installer attempt returning 3010 and the other reporting the shared recovery record. Administrator and standard reruns returned 4 before Restart. |
| Real restart and privilege handoff | The Windows boot sequence advanced from 8 to 9. The standard rerun returned 3 before administrator verification, with no project output. The covering administrator phase re-probed the installed compiler and SDK and exited 0. |
| Abrupt interruption | A protected fixture child announced its PID. Killing the provisioning process reaped the child before its completion marker. On the same boot, the standard worker returned 3 and the administrator rerun returned 4. |
| Restart after interruption | The Windows boot sequence advanced from 9 to 10. The standard rerun returned 3 until the covering administrator re-probe exited 0. |

The restart and interruption installer was a controlled executable. The reboots, worker accounts, recovery journal, mutex, child-process supervision and administrator re-probes used their production Windows paths. Native tests also exercised cooperative cancellation, contention and partial retries with deterministic fixtures.

Release v145 code analysis passed for both builds. The corrected candidate had 123 native tests reported passed and the final pytest suite reported 463 passed and 48 skipped. The elevated opt-in native test bodies did not run on the workstation. The added boot-sequence regression first failed against the original recovery decoder and passed after the fix. Formatting, release version validation and local release-note rendering also passed.

### Repaired worker retry

On the same disposable clone, the independent Microsoft .NET Framework 4.8 Developer Pack installed with exit 0. The standard worker observed registered SDK version `4.8.03928`. The pack was downloaded from Microsoft, had a valid Microsoft Authenticode signature and SHA-256 `b37882cda5610b291b2a984e4c2270f67a448f79d6b1f78337736c95b35c5a7f`. Its installation was a separate operator step. The approved Build Tools layout was reused as staged. [Microsoft .NET Framework 4.8 Developer Pack](https://dotnet.microsoft.com/en-us/download/dotnet-framework/net48)

The 0.4.7 warm machine phase returned 0 with zero audited bootstrapper launches. The ensuing standard Editor run advanced past the earlier `SwarmInterface` failure and completed 2,098 actions. UBT selected MSVC 14.50.35739 from `VC/Tools/MSVC/14.50.35717` and Windows SDK 10.0.26100.0. The `HarborGameEditor` receipt identified UE 5.9.0 CL 0, Win64 Development x64, BuildId `3d06ed81-6ca0-4e66-a400-e3e4b39be028`, and SHA-256 `d8c9577ef37ac2d105f3e98850c416a26e2839512bf5d6c3f738a950cb7c2459`. The three project and plugin module products were independently verified from the build result.

The first map commandlet produced asset files but reported missing Cascade and SequencerScripting registrations and exited with errors. The controller retained the initial maps, enabled both plugins for the fixture Editor, and reran the incremental Editor build and map generation successfully. The checked-in engine-aware materializer now enables available SequencerScripting for Editor and continues to enable available Cascade.

The prepared clone completed the following ordinary packages. Receipt validation checked UE 5.9.0 CL 0, x64, Win64 Development and the exact target and role. UAT completed build, cook, stage and archive. UBT reported the same pinned compiler and SDK in both initial package runs. The Client's leading setup prepared AutomationTool, ShaderCompileWorker, UnrealPak and the Shipping bootstrap executable.

| Run | Target | Native executable bytes | Matching stage and archive SHA-256 |
| --- | --- | ---: | --- |
| Client | `HarborGameClient` | 218,472,960 | `f55a5cf7a407c863d2c30ce0e8d61d612aa56961c222918480368b99c86b705c` |
| Server | `HarborGameServer` | 199,629,824 | `0c3923e7224dc863784f6ce3272b882f8aaae0043dc19751b1e42970e8f52285` |
| Warm Client | `HarborGameClient` | 218,472,960 | `f55a5cf7a407c863d2c30ce0e8d61d612aa56961c222918480368b99c86b705c` |
| Prepared Client with `setup` omitted | `HarborGameClient` | 218,472,960 | `f55a5cf7a407c863d2c30ce0e8d61d612aa56961c222918480368b99c86b705c` |

Both repeat Client phases returned 0 without checkout preparation. For `package_client_external` the controller used a schema 1 profile with no managed grants and ran only the standard phase. It exercised tools already present on the repaired clone from the earlier jobs. The successful standard Editor and package runs also verified that the worker could continue after the interruption and the covering administrator re-probe.

The maintainer accepted **Milestone 5 for 0.5.0** with the .NET Framework SDK defined as a worker-image prerequisite. The cold 0.4.6 run verified managed compiler and Windows SDK installation. The 0.4.7 qualification build verified recovery and completed the Editor and package sequence on the same clone after the operator supplied the missing baseline SDK. Together these runs constitute the acceptance evidence. They used two executable revisions and included an operator repair between phases. The reproduction starts with the registered .NET Framework SDK present and the compiler and Windows SDK absent.

The compact evidence and VM controllers are retained outside the worktree under `out/prov07` on the qualification host. Earlier PR49 and UE-02 evidence supplied reusable inputs and established prior coverage.

### Reproduction

1. Clone the approved pre-install checkpoint or create a fresh Windows guest. Verify the source and clone identities and disk paths before starting the clone. Give the administrator and standard worker separate Windows identities. Verify the registered .NET Framework SDK in the worker image. Confirm the pinned compiler family, Windows SDK and generated engine tools are absent before launching the cold handoff.
2. Stage immutable job inputs and record the CLI revision and SHA-256, definition and handoff digests, approved profile digest, and the independently approved full-layout digest. Give the standard token write access to the checkout, game subdirectory and fresh outputs. Inventory the same paths after the read-only and blocked controls. Verify the actual installer process count from Windows process-creation events. Use a disposable alteration of the layout and restore its approved bytes before launching the vendor installer.
3. Run `build_editor` with the shared job parameters. Start with administrator `Machine` and run standard `Worker` only after exit 0. Collect `environment.json`, `source-setup` logs and receipts, Editor build result and target receipt, and UBT's actual selection. Generate the HarborGame maps using the source Editor that was just built. [Fixture preparation](unreal-fixture-reproduction.md#win64-launcher-execution)
4. Run `package_client` and `package_server` one at a time with new output paths. Verify Build, Cook, Stage and Archive in `uat.stdout.log`. Read the exact target receipt named in `package-result.json`. Hash the binaries independently under `stage/WindowsClient` and `archive/WindowsClient`, and the corresponding `WindowsServer` paths. Repeat the machine phase and warm standard run, then run `package_client_external`.
5. Exercise contention and restart with a protected harmless fixture and disposable paths. Exercise cancellation or interruption while a fixture child is known to be active. Record each exit, the observed child termination and guest boot before and after a full Restart. Preserve the administrator re-probe and the first successful standard-worker continuation. Keep guest and host logs distinct from historical runs.

Keep compact receipts outside the disposable guest and the worktree. Remove only disposable build output after the results have been verified. Preserve the approved layout, source seed and dependency cache.
