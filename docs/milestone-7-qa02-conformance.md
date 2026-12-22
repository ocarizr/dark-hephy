# QA-02 engine substitution

The [shared format 2 definition](../fixtures/engine-conformance/Build.dh) binds `flavor=development` in both paths. The native test replaces only the engine resource, including its project and scene identifier. The production CLI reads the fixture unchanged and selects the real Unreal adapter.

| Case | Synthetic MSTest | Production CLI with controlled tools |
| --- | --- | --- |
| Named QA pipeline | Validation writes a marker, Smoke returns a passing result and count of one, and ordinary Development Game packaging produces a `QuartzPlayer` bundle. Asserts plan order, execution order, and alternating lower, run and collect events. | Production CLI plans and runs validate, test and package. The editor stand-in verifies validation precedes Smoke. The production adapter consumes a completed one-case Automation report and qualifies the `Marina` stage and archive. |
| Compile and preflight | A Development Game build returns a `QuartzPlayer` receipt. Built-in preflight builds `QuartzWorkbench`, validates, then collects completed Smoke. | The controlled UBT and Editor produce receipts for `Marina` and `HarborClient`. Preflight asserts build, validation and Smoke in order. |
| Strict package | The planner reports unsupported strict inventory before invoking any operation. | The controlled Unreal installation lacks strict-package qualification. The same strict request fails before producing ordinary output. |
| Prerequisite and failure handling | Missing toolchain blocks doctor and run. A native exit of 47 bypasses collection. Missing, malformed, incomplete or failed Smoke receives no typed product. Complete evidence from a different step directory fails Execution's provenance check. Package never runs after a failed Smoke step. | Missing Editor blocks the pipeline before it writes output. Native failure, missing or malformed output, incomplete or failed tests and a mismatched log count stop before packaging. |

The synthetic adapter interprets its own `.synthetic` descriptor, target variants and toolchain marker. Its runner interprets the lowered invocation in process and writes deterministic files. Collection checks file contents, and the test separately reads the evidence returned by real Execution. The test composition uses real Language, Application, Workflow and Execution. The Unreal comparison uses real production discovery, lowering, process launch, and evidence validation with Python stand-ins for Editor, UBT and UAT. The two harnesses run separately.

## Build and isolation

`synthetic_engine_test` is a Windows MSTest project under the shared MSBuild inventory. Its direct project references are `application` and `engine_contracts`. The repository archives recorded by the MSVC v145 linker are `application`, `artifacts`, `build_specification`, `content_policy_contracts`, `environment_contracts`, `execution`, `language`, `syntax` and `workflow`. The QA-02 build recorded the `content_policy` and `environment` implementation archives before QA-03 split out their contracts. The automated check walks direct and transitive inventory edges and reads the actual `link.read.1.tlog`. It also checks the adapter's includes. The Windows native build and the Linux and macOS plan projections keep the test target out of the production graph. The production CLI rejects the synthetic provider, and the release packaging checks verify exact archive membership.

Build the Release solution and run the native suites with [the ENG-05 runner](milestone-7-eng05-qualification.md#run-qualification). Set `DARKHEPHY_BINARY` to the executable from that build before running the comparison and isolation checks.

```powershell
python -m pytest python/tests/cli/test_engine_conformance.py python/tests/build_checks/test_synthetic_link_isolation.py
```

The test-first run built the new DLL with an empty capability advertisement and failed `PortablePipelineProducesOrderedEvidence` in Workflow capability resolution. The adapter made that test pass. The preflight case then exposed that the built-in editor step leaves target selection to the adapter. The adapter now resolves its own probed default for that step. The test uses the existing binding, planning, execution and composition boundaries.

## Local validation

- The Windows Release solution built with MSBuild 18.11.1 and MSVC v145 14.51.36231. VSTest discovered 250 cases across 20 DLLs. The ENG-05 report recorded 239 passed and 11 optional skips, including seven passing synthetic cases.
- Python 3.14.3 with pytest 9.2.0 collected 784 cases and reported 714 passed and 70 skipped on Windows. The 11 production-binary conformance cases and three isolation checks passed.
- The focused ENG-04 characterization, release and link-isolation suites passed all 74 cases. Windows build parity passed for 46 targets, 167 sources, 115 dependencies, 18 static archives and 73 standalone public headers. The Linux and macOS MSBuild projections matched the inventory, with 24 targets, 107 sources and 64 edges each.
- The format and ENG-02 gates passed. The engineering register retained 135 legacy identities with no blocking findings or exceptions. The synthetic lowering function is 42 lines, just above the preferred 40, with capability checks, qualified variant resolution and invocation construction in one place.

## DIST-02 handoff

Run real Harbor preflight with completed QA-01 Smoke on the release candidate. Rerun the qualified Launcher and pinned-source Win64 build and strict package cases, including Pak, IoStore with companion Pak, selected maps, boot proof and content policy. Retain native reports, engine identity, verified products, and independent publication readback. Rerun the candidate's Linux and macOS builds and CLI suites on those hosts. The controlled runs establish adapter substitution and error propagation. Live engine behavior, strict inventory, and vendor publication remain release qualification work.
