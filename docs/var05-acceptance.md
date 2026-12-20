# VAR-05 and Milestone 4 acceptance

The gate is one format 2 definition, one module and one named pipeline for both input sets across five entry points. The retail engine is Epic Launcher UE 5.9.0 final with CL and editor BuildId `61469031`, MSVC 14.50.35739 from family 14.50.35717, Windows SDK 10.0.26100.0 and bundled .NET 10.0.203. The worker uses the checked-in HarborGame C++ fixture and publishes to a disposable directory store with an explicit `qa` grant.

| Input set | Public inputs | Expected resolved package | Expected QA directory relative to the definition |
| --- | --- | --- | --- |
| Definition default | Omit `flavor`, set branch environment to `local`, pass `build_number=1` | Configuration `development`, role `game`, platform `windows`, target `HarborGame`, strict selected-scene legacy Pak | `qa/local/1` |
| Shipping override | Pass `flavor=shipping`, set branch environment to `release`, pass `build_number=42` | Configuration `shipping`, role `game`, platform `windows`, target `HarborGame`, strict selected-scene legacy Pak | `qa/release/42` |

Both runs resolve the typed store `@qa`. The module exports the default configuration and the target from its private project name. The pipeline copies the target into a local binding. Both cases verify inventory without boot. The fixture's source default map is the selected `/Game/Maps/Requested`.

## Merged evidence and regression audit

| Work item | Coverage and local reproduction |
| --- | --- |
| VAR-01, [#41](https://github.com/ocarizr/dark-hephy/pull/41) | `tests/language_test/private/language_test.cpp` and `python/tests/cli/test_cli_variables.py` cover forward declarations, lexical lookup and shadowing, canonical module reuse, nested import alias privacy, rejected reads of private bindings, unknown bindings and cycles. |
| VAR-02, [#42](https://github.com/ocarizr/dark-hephy/pull/42) | `TypedParametersResolveIntoExistingWorkflowFields`, `test_typed_workflow_matches_literal_plan_and_runtime_evidence` and the typed diagnostic cases cover imported and literal defaults, field type mismatches, resource-reference kinds and same-named resources in distinct namespaces. The positive fixture compares plans and runtime identity against equivalent literals. |
| VAR-03, [#43](https://github.com/ocarizr/dark-hephy/pull/43) | `test_required_inputs_remain_checkable_and_use_existing_package_checks` covers offline checking, absent and empty inputs, invalid integer, duplicate/unknown inputs and duplicate resolved scenes. `test_interpolated_package_matches_literal_plan_and_run` exercises explicit CLI/CI value over a conflicting declared environment value, environment over default, and fallback to the default. It compares plan, named doctor, and runtime identity using the same effective values. The native interpolation test counts one read per declared environment source even when two parameters share that source. Dispatch parses the inputs once and plans and executes from that resolved definition. |
| VAR-04, [#44](https://github.com/ocarizr/dark-hephy/pull/44) | `ScansInterpolationEscapesInTheSelectedFormat`, `InterpolatesPublicScalarsWithoutRescanningText`, and `python/tests/cli/test_input_sources.py` cover escaped markers, literal inserted text, scalar rendering and templated defaults, privacy, cycles, deferred validation and containment checks. Named commands reject absent or invalid inputs before claiming output. Direct real-engine controls use the same VAR-05 definition. |
| Compatibility | The native language suite and `python/tests/cli/test_cli_variables.py` cover format 1, early format 2 with typed literals and resource references, and the current edition features. The existing `studio_validate` wrapper contract tests still pass in `python/tests/cli/test_input_sources.py`. |
| Secret providers | `test_secret_runtime_authorizes_only_selected_consumer` runs the native CLI with a disposable worker for both providers. Check, plan, doctor, denied workflows and attempts to supply a secret as a public input perform no read. The approved step calls the worker once. The native worker command takes the provider and approved grant identifiers. The retrieved text enters only the approved child environment. Success and fixed failure diagnostics suppress the canary in stdout and stderr, and the step writes no receipt or files. `python/tests/provisioning/test_secret_worker.py` checks pinned Azure vault/name/version and AWS ARN/version requests with mocked SDK clients, the allowed workload credential chains, text-only transport and the single approved consumer process. The packaging job has no secret declaration or grant. Live cloud identities and secret reads were outside this run. |
| UE-01 | [Prior Launcher evidence](unreal-package-qualification.md#ue-01-launcher-590-final) used format 2 on the same retail identity. It verified strict Development and DebugGame with first-world boot, and verified strict Shipping inventory and QA publication with boot omitted. |
| UE-02 | [Prior source evidence](build-qualification.md#ue-59-source-matrix) used the official UE 5.9.0 source checkout for ordinary Win64 Development Client and Server packages. VAR-05 uses Game on the installed engine. |

Run the complete MSTest and pytest suites from the [native development guide](native-development.md#development-checks). Use `python -m pytest python/tests/cli/test_input_sources.py python/tests/provisioning/test_secret_worker.py` for the input and secret contracts.

## Reproduce the worker matrix

Use the Milestone 4 example and test harness at commit `b626e6e` for the original directory-tree replay. The [Milestone 6 CI example](ci.md#typed-harbor-qa) now publishes verified ZIPs. On a provisioned Windows worker, build the native Release CLI. Set two existing engine roots. The second engine only runs BuildGraph from its already built AutomationTool and script assemblies. A separate path keeps the outer BuildGraph invocation and the retail package UAT invocation on separate AutomationTool mutexes.

~~~powershell
$ue = 'D:/EpicGames/UE/UE_5.9/UE_5.9'
$graph = 'D:/Projects/UnrealEngine'
$work = 'D:/v5'
$bin = (Resolve-Path out/windows-x64/Release/darkhephy.exe).Path

New-Item -ItemType Directory -Path "$work/Build/Tools", "$work/typed-qa/qa" -Force
Copy-Item $bin "$work/Build/Tools/darkhephy.exe"
python python/qualification/unreal/unreal_qualification_fixture.py materialize "$work/typed-qa/p" --engine $ue
& "$ue/Engine/Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe" "$ue/Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll" HarborGameEditor Win64 Development "-Project=$work/typed-qa/p/HarborGame.uproject" -NoHotReload
python python/qualification/unreal/unreal_qualification_fixture.py maps "$work/typed-qa/p/HarborGame.uproject" $ue "$work/maps"
@{
    schema = 1
    effects = @('read', 'write_scratch', 'publish')
    stores = @{ qa = @{ allowedRoot = "$work/typed-qa/qa" } }
} | ConvertTo-Json -Depth 5 | Set-Content -Encoding utf8 "$work/profile.json"

$env:DARKHEPHY_VAR05_WORKSPACE = $work
$env:DARKHEPHY_QUALIFY_UE59 = $ue
$env:DARKHEPHY_VAR05_GRAPH_ENGINE = $graph
python -m pytest python/tests/unreal_qualification_checks/test_typed_qa_qualification.py -v -rs
~~~

Use a fresh short-path scratch directory. Run the cases serially. The harness copies the definition and module verbatim and runs the commands from the checked-in wrappers. The recorded worker arguments include the trigger selections and SHA-256 of both files. Each case writes `evidence/<entry>-<flavor>` with CLI arguments, plan, named doctor output, run and UAT status, target and publication receipts, and a concise result. It verifies the staged files against the inventory and the committed files against the schema 2 receipt, including sizes, SHA-256 and the canonical receipt key. Both publish steps for a case must return the same receipt for the same verified stage. Each independent cook has its own verified payload and digest. The harness removes the run and QA payload after verifying that case.

### Worker layers exercised

| Entry | Command path used by the local run |
| --- | --- |
| Local | Windows PowerShell executes `typed-qa/Invoke-HarborQa.ps1` with the public inputs. |
| Jenkins | The harness selects the checked-in `Harbor QA` stage, maps its declared build parameters to environment variables and runs that literal `powershell` step body in Windows PowerShell. |
| Horde | The harness derives options from the checked-in job template. Epic AutomationTool runs the actual BuildGraph script, applies its restrictions and executes the `DarkHephyHarborQa` node and its `Spawn` task. |
| TeamCity | The harness maps the declared `env.*` parameters from the checked-in build type and runs its actual `scriptContent` through Windows `cmd.exe` and Windows PowerShell. |
| CircleCI | The harness reads the checked-in YAML, selects the workflow and job using the pipeline parameters, resolves the declared environment mappings and runs the actual `run` body with its declared shell. |

Jenkins controllers and plugins, Horde orchestration and pools, the TeamCity Kotlin DSL compiler and server, and hosted CircleCI workflow scheduling and retention require service-side qualification. Worker checkout, service credentials, UI and API form rendering, report upload and remote storage are outside the local worker checks.

### Rejection controls

From the prepared worker, use the same `--file` and `harbor_qa` with `doctor`, `plan` and `run`. Use a fresh `--out` for each `run`. Clear `DARKHEPHY_INPUT_QA_BRANCH` to test a missing required input, then set it to `local` and test `--input flavor=Shipping`, `--input destination=@quay` and `--input build_number=01` individually. Set the branch to `../../escaped` to test traversal. For the policy check, use a separate operator profile granting only `qa/local` and set the branch to `release`. Each command must exit 2, with no claimed run directory or new QA drop. `check` still accepts the structurally valid definition with a missing branch.

## Results and version decision

**Milestone 4 qualifies for 0.4.0.** All ten worker cases passed using the release build from merged base `a3bf617`. The version bump changes only the reported version in the executable. The public input and secret audits, rejection controls and local health checks passed. Hosted orchestration and live cloud secret stores remain outside the qualified worker scope.

The recorded worker-copy SHA-256 is `8ae6394d4edcab304505fab82dd934805abf9413bad98f370a2c640b76b2838a` for `Build.dh` and `b9fc1c392db34e9b0b8db11c36c1b8ee79b3272609174b6d7310c83f0c468cd8` for `defaults.dh`. Git stores both files with LF endings. The worker copies had a CRLF final line ending and identical source text. The LF-normalized hashes are `e804ee5768f5495bd171442f577ed593daedeaca820a0c01d3042adb056e09cc` and `8b32e0efaccf79e9cbb45565e8e95d11528eedf805bdc155d2a0c6f9ca2d819d` respectively. Every case returned exit 0 from its worker command, matched named doctor and plan with its expected input set, verified the Win64 x64 Game target receipt and published and replayed the same verified stage. Each row records its own native executable and QA receipt hashes.

| Entry | Configuration | Verified files | QA receipt SHA-256 | Game executable SHA-256 |
| --- | --- | ---: | --- | --- |
| Local | Development | 41 | `12857affa5c4043a0cf967b711c949e7ed3bc3f249e7dc5d98ff7903f3e6e78b` | `623094670b4778a536993e4c02a5aceb5f83f9680866a373e4829cebbcaf8019` |
| Local | Shipping | 23 | `bb430da6abbcfed355333117e0272403edd3ab6ad1eee45ae72890dfc6ac2963` | `590fe1be9d7aad89ae9231db822c44045ccb85e2aa9e06b961b288d41803eaae` |
| Jenkins | Development | 41 | `8e6f5a7dadf2355112cd6f29c14ee8b06ecb7e0c65efe8e0c755d3e310ec4dfa` | `7a2e9caed9bf7268fc434954655d7efc2ebd265bccc104604389b6e192926ae1` |
| Jenkins | Shipping | 23 | `833ad543627cf6891a6a2bf7fa6770cbc0bf120fb2909eb1b750d600566fc42f` | `590fe1be9d7aad89ae9231db822c44045ccb85e2aa9e06b961b288d41803eaae` |
| Horde | Development | 41 | `cef6558a6d68d3fbe51a23a2d1863f3671ff517cbe572653733327ea00b830e6` | `203046cc17105ca41476d4662a45199e18105df4b6d65f9a6cd0c8477dea5981` |
| Horde | Shipping | 23 | `e9f788050fa9c4a8e951ed493d207b97504228cf89999594e2406c9b4ed01c27` | `590fe1be9d7aad89ae9231db822c44045ccb85e2aa9e06b961b288d41803eaae` |
| TeamCity | Development | 41 | `6ed5b126e083ed19b096069f2faf06371ec23a5b572b1bf09f99437e5558a9b8` | `806c397310f9ba76e6fc84c2f28882775884c529d79536f8792772ae3b16c65e` |
| TeamCity | Shipping | 23 | `b21fb4c1df7be3c7e99c7a729e932fee7cc5595fd9f971bfd86b3f7d132f2efd` | `590fe1be9d7aad89ae9231db822c44045ccb85e2aa9e06b961b288d41803eaae` |
| CircleCI | Development | 41 | `40e51566ef95d8fa597c63ad2d832c861afc9696c4d51ccfffb4f685a3341472` | `2a3484f9038158198c1f2fd22630ac93af2df76501c6ab335ca110ffe088b3a7` |
| CircleCI | Shipping | 23 | `53997a2093fe241330e44e79ac5740e7dc008800d4fde0fe1c2afe54be297cc8` | `590fe1be9d7aad89ae9231db822c44045ccb85e2aa9e06b961b288d41803eaae` |

Local checks used MSBuild v145 Release with native code analysis, MSTest (106 passed), pytest (455 passed and 48 opt-in cases skipped), the Windows ASan build and pytest (455 passed, 48 skipped), and the repository format check. The separate input-source and secret suite passed all 30 cases. The ten retail worker cases were run separately.
