# Milestone 5 provisioning acceptance

PROV-07 covers a disposable Windows x64 worker and the UE 5.9.0 source recipe at Epic revision `3eff67728f3af055923319b71972e86b39cc77bd`, CL 0. Use the [operator guide](unreal-source-prerequisites.md) to prepare the approved layout and the [CI phase script](ci.md#source-build-on-a-disposable-windows-worker) for the handoff.

## Reviewed contracts

| Work item | Contract exercised by qualification |
| --- | --- |
| PROV-01 · Source environment | `engine.default` identifies the exact Git checkout before generated tools exist. Named `doctor` and `plan` distinguish machine requirements from checkout requirements and leave project and checkout products untouched. |
| PROV-02 · Managed preview | A leading `setup` exposes an install action only for a missing supported component covered by a matching operator recipe and grant. Plan records the executable and layout digests, version and required authority. |
| PROV-03 · Machine execution | The elevated `--managed-setup-only` phase rechecks protected local inputs, confines the installer process tree and verifies observed versions. It leaves project work and run artifacts to the standard phase. |
| PROV-04 · Microsoft recipe | The approved offline Build Tools 18.11.1 layout supplies MSVC, ATL and the Windows SDK. The shared payload launches once when both compiler and SDK are missing. UBT selection is measured independently of install inspection. |
| PROV-05 · Source lifecycle | The standard worker uses checkout-local tools, builds HarborGame Editor and produces ordinary named Client and Server packages. An externally prepared worker can run an eligible workflow without `setup`. |
| PROV-06 · Recovery | The machine mutex serializes installers. The recovery record blocks standard execution through a pending or interrupted install. After a full Windows restart, a covering administrator phase must verify prerequisites before work resumes. |

## Run identity

The qualification host exported `PR49-VerifiedColdBaseline` from the designated Hyper-V VM, imported it as `DarkHephy-PROV07-Qualification` with a new VM ID, and verified that the clone's attached disk chains were independent. The original VM and its checkpoints were preserved. The clone reused the approved protected Microsoft layout, pinned Epic checkout and a copied GitDependencies cache. PR49 installer, UBT and binary results are historical evidence. The PROV-07 receipts identify the new runs separately.

| Input | Observed identity |
| --- | --- |
| Windows guest | Windows 11 x64 build 26300 |
| Source revision used to build the qualification CLI | `baebec9e833077397a36ab72bda4518389a5b9da` |
| Qualification CLI SHA-256 | `1dab915d3bb71d82ead4aaa0512c272efc55ac73eb5540f8c28fc1e7937ee8a8` |
| Microsoft bootstrapper SHA-256 | `3b21743cfbd0458e7f4dba87981fb8b99602a974c7439b857878cfa3e9fba5f2` |
| Microsoft full-layout SHA-256 | `24c0c034f0052dd280e9cb43a2d0308f919179b26e33a5b59a5cbb71bbc053e5` |
| Cold approved profile SHA-256 | `32c0071af01b6508e701f80fe42ab6ae82281b2d82879be1d69b1e8305a72a25` |

## Mandatory gates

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

## December 13 cold run

The first run reached UBT but stopped before compiling HarborGame Editor. Both the 64-bit and 32-bit `NETFXSDK` registry locations were absent. UBT's `SwarmInterface` rules require a .NET Framework SDK independently of the bundled .NET 10 tools and the approved MSVC/Windows SDK offline layout. The operator guide documents the required baseline. The initial cold run leaves Milestone 5 open and selects the 0.4.7 patch.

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

Host Release code analysis passed. The starting candidate had 122 native tests passed and pytest reported 462 passed and 48 skipped. The opted-in elevated native cases were not activated in the host run. The compact evidence and VM controllers are retained outside the worktree under `out/prov07` on the qualification host. Earlier PR49 and UE-02 evidence supplied reusable inputs and established prior coverage.

## Reproduction

1. Clone the approved pre-install checkpoint or create a fresh Windows guest. Verify the source and clone identities and disk paths before starting the clone. Give the administrator and standard worker separate Windows identities. Inventory the expected installed component paths and the engine checkout before launching anything.
2. Stage immutable job inputs and record the CLI revision and SHA-256, definition and handoff digests, approved profile digest, and the independently approved full-layout digest. Give the standard token write access to the checkout, game subdirectory and fresh outputs. Inventory the same paths after the read-only and blocked controls. Verify the actual installer process count from Windows process-creation events. Use a disposable alteration of the layout and restore its approved bytes before launching the vendor installer.
3. Run `build_editor` with the shared job parameters. Start with administrator `Machine` and run standard `Worker` only after exit 0. Collect `environment.json`, `source-setup` logs and receipts, Editor build result and target receipt, and UBT's actual selection. Generate the HarborGame maps using the source Editor that was just built. [Fixture preparation](unreal-fixture-reproduction.md#win64-launcher-execution)
4. Run `package_client` and `package_server` one at a time with new output paths. Verify Build, Cook, Stage and Archive in `uat.stdout.log`. Read the exact target receipt named in `package-result.json`. Hash the binaries independently under `stage/WindowsClient` and `archive/WindowsClient`, and the corresponding `WindowsServer` paths. Repeat the machine phase and warm standard run, then run `package_client_external`.
5. Exercise contention and restart with a protected harmless fixture and disposable paths. Exercise cancellation or interruption while a fixture child is known to be active. Record each exit, the observed child termination and guest boot before and after a full Restart. Preserve the administrator re-probe and the first successful standard-worker continuation. Keep guest and host logs distinct from historical runs.

Keep compact receipts outside the disposable guest and the worktree. Remove only disposable build output after the results have been verified. Preserve the approved layout, source seed and dependency cache.
