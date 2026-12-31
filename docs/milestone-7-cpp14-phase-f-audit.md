# CPP-14 Phase F engineering audit

**OPEN / BLOCKED. CPP-14 and Phase F acceptance remain open.** The audit covers merged [`84d1f5285f1635df41092987c4a5d8d64ede4de7`](https://github.com/ocarizr/dark-hephy/commit/84d1f5285f1635df41092987c4a5d8d64ede4de7), version 0.6.33. The clean reusable checkout matched fetched `origin/main` before the audit branch was created. The initial audit examined 0.6.33. PR #114 also carries the 0.6.34 corrections reviewed below. Engineering and QA sign-off remains pending.

The corrected CLI checks output completion before returning. The corrected UGS receipt reader labels metadata failures at the provider boundary. Visual Studio runtime views and generated-header navigation were subsequently verified. Documented owner review remains open. Corrected CLI timings are within the 10% threshold and unnecessary archive/link work is gone. The build and scheduling follow-ups reduced the Windows no-change cost. The project accepts the residual Dark Hephy build cost in its own CI (F14-6). Required hosted health (F14-5) and documented Engineering, QA and domain-owner reviews (F14-4) remain open. Live Unreal performance is a separate DIST-02 runtime check. [Roadmap and acceptance scorecard](milestone-7-engineering.md#acceptance-scorecard)

## 0.6.34 correction evidence

The product changes are at [`bc81807799f0a3bc6f10cd374a4fa8a0d1aedaa6`](https://github.com/ocarizr/dark-hephy/commit/bc81807799f0a3bc6f10cd374a4fa8a0d1aedaa6). The 0.6.34 correction uses the required patch increment and retains the 0.6.33 audit below as the baseline for the findings. Final spacing corrections leave the implementation tokens unchanged. Raw local reports are in ignored `out/cpp14/corrections/`.

| Finding | Correction and verification |
| --- | --- |
| F14-1 · CLI output completion | **Locally verified.** The CLI flushes output before checking a completed command and flushes each final diagnostic. A prior typed command failure retains its code and message. Three Windows MSTest regressions failed against the uncorrected CLI and passed after the correction, covering help/version, `check`, immediate write rejection, deferred sync failure and primary diagnostic precedence. The binary-level `/dev/full` regression requires a host with that character device and skipped on Windows. [Command entry](../src/cli/private/command_line.cpp) · [Native regressions](../tests/cli_test/private/command_line_test.cpp) · [Host regression](../python/tests/cli/test_cli_entry.py) |
| F14-2 · UGS receipt diagnostics | **Locally verified.** Platform takes a neutral subject label. UGS supplies its resume receipt label, Unreal retains its existing metadata diagnostic and Perforce still projects the redacted provider message. The application and Editor resume regressions failed with the old label, then verified the typed size failure and no reuse output. The application suite also checks a canonical but unreadable-as-file receipt and successful replay and promotion. [Platform reader](../src/platform_contracts/public/bounded_metadata.hpp) · [UGS boundary](../src/ugs/private/receipts.cpp) · [Replay regressions](../tests/ugs_test/private/distribution_test.cpp) |
| F14-4 · Manual owner review | **Open.** The committed engineering gate measured 559 files, 1,142 advisories, zero legacy identities, zero exception records and zero blocking findings. The changed advisories cover the archive fixture sequence, Windows process wait loop, shared metadata reader and extended platform and UGS test cases. The fixture sequences keep ownership and before/after evidence together. The wait loop keeps wait, cancellation, timeout, response and job-state failures explicit. Maintainer and domain dispositions for the candidate remain required. |
| F14-5 · Hosted health | **Open.** The Windows verification below exercised the corrected locally built revision. The earlier tree-identical macOS run is evidence for 0.6.33. The full required hosted matrix and reviewer approvals are due on the corrected tree. |

The v145 x64 Release code-analysis build finished with zero reported warnings and errors. Native parity verified 50 targets, 196 sources, 114 edges, 20 archives and 75 standalone public headers, including Windows compiler and analysis command evidence. VSTest discovered 296 cases and recorded 285 passes, 11 opt-in skips and zero failures or blocked cases. The regular Windows pytest selection returned 766 passes and 76 skips, with 16 known Python 3.14 deprecation warnings. The offline release selection passed all 70. On Windows ASan, 19 focused CLI and UGS tests passed, and the parent-before-descendant fixture verified the job remained supervised through descendant completion. Formatting, the committed zero-debt check, the release classifier and the changelog check passed. The checked behavior includes failed-process mapping, cancellation, timeout, controlled ENG-04/QA-01/QA-02, and isolation. The corrected sources preserve the audited Natvis layout and logical include mapping. Linux and macOS Release, Debug and ASan MSBuild projections again matched the expected inventory. The projections record evaluation on Windows.

```powershell
msbuild DarkHephy.sln /m /p:Configuration=Release /p:Platform=x64 /p:RunCodeAnalysis=true
py python/build/native_parity.py --msvc-analysis --report out/cpp14/corrections/windows-parity.json
$runner = (Get-Command vstest.console.exe).Source
$suites = (Get-ChildItem out/windows-x64/Release/*_test.dll).FullName
& $runner /ListTests @suites
py python/tests/build_checks/run_native_tests.py --runner $runner --report out/cpp14/corrections/native.trx @suites
$env:DARKHEPHY_BINARY = (Resolve-Path out/windows-x64/Release/darkhephy.exe).Path
$env:DARKHEPHY_TEST_VSTEST = $runner
py -m pytest python --ignore=python/tests/release_checks -rs
py -m pytest python/tests/release_checks
py -m python.formatting.check_format
py -m python.engineering.check_engineering --base origin/main --revision HEAD --release
py python/release/classify_version.py origin/main HEAD
py python/release/changelog.py check --base origin/main
```

### Corrected Windows timing

The ENG-04 harness ran three seven-trial batches each for 0.6.0, 0.6.33, and 0.6.34, rotating their order on the same host and toolchain. The reference binary SHA-256 was `C1C7962F847B2F3439C0D7CA8A3F3427B166BE31CA611C765DBE2142B1570C07`. The corrected plain Release binary SHA-256 was `2AA476081F185B2832A451FD688AD1E39E4BC4FEB13432D7B28D82AC273BE29B`. The raw batches are `timing-*.jsonl` and the comparison is `metrics.log` in the correction evidence directory.

| Command | Condition | 0.6.0 median ms | 0.6.33 median ms | 0.6.34 median ms | Wall change vs 0.6.0 | 0.6.0 → 0.6.34 peak MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Startup | Cold | 12.74 | 12.72 | 12.48 | −2.0% | 7.52 → 7.55 |
| Startup | Warm | 11.94 | 11.95 | 11.68 | −2.1% | 7.52 → 7.55 |
| Check | Cold | 13.22 | 12.88 | 13.04 | −1.4% | 7.94 → 8.08 |
| Check | Warm | 11.85 | 12.33 | 12.60 | +6.4% | 7.93 → 8.08 |
| Plan | Cold | 15.51 | 15.53 | 15.72 | +1.3% | 8.33 → 8.66 |
| Plan | Warm | 14.15 | 14.23 | 13.64 | −3.6% | 8.33 → 8.66 |
| Preflight | Cold | 268.92 | 277.26 | 265.96 | −1.1% | 8.98 → 9.50 |
| Preflight | Warm | 191.69 | 201.87 | 199.63 | +4.1% | 8.72 → 9.25 |
| Package | Cold | 124.00 | 126.38 | 129.97 | +4.8% | 9.00 → 9.48 |
| Package | Warm | 119.97 | 123.51 | 121.11 | +1.0% | 9.01 → 9.49 |

Every corrected CLI wall and memory median is within 10%. Windows now waits on the leader handle for up to the existing polling interval, then checks cancellation, deadline, response and job completion. It still waits for surviving job members and rejects failures. In the like-for-like rerun, cold and warm preflight were 4.1% and 1.1% faster than 0.6.33. The earlier +33.1% warm preflight difference did not recur when 0.6.33 was included as a control. [Windows process supervision](../src/platform_services/private/process_windows.cpp) · [Platform tests](../python/tests/build_checks/test_platform.py)

**F14-6 · Initial 0.6.34 comparison after the archive fix.** The Windows v145 librarian now tracks its full input set. The regression fixture checks an unchanged build, removal of a member, another unchanged build and re-addition. A solution build with no edits issued **zero C++ compiler, librarian and linker invocations in all three corrected trials**. The wall median was 3.210 s versus 1.892 s for 0.6.0 (+69.6%), and MSBuild parent peak working set was 135.28 MiB versus 110.13 MiB (+22.8%). The prior audit recorded 20 librarians and 22 linkers on each no-change candidate trial. The corrected build still evaluates 50 projects versus 19. The diagnostic summary showed 174 MSBuild task calls versus 65 and 50 include-view preparations on the corrected tree. Those parallel task totals are diagnostic counts and durations. The wall samples still show residual project evaluation, reference resolution and include validation cost. The Windows no-change follow-up below repeats this comparison after the build optimization. [Windows archive settings](../build/native-visual-studio.props) · [Archive regression fixture](../python/tests/build_checks/test_build_parity.py#L254)

For the corrected timing repeat, keep the same ENG-04 build and fixture commands below and run three seven-trial batches per executable, rotating 0.6.0, 0.6.33 and 0.6.34. For each of 0.6.0 and 0.6.34, alternate three no-change `/t:Build /m:8 /nr:false /p:Configuration=Release /p:Platform=x64` samples with the same output directory used for its build. Count `CL.exe /c`, `Lib.exe /` and `link.exe /` from normal-verbosity logs. Run an extra no-change pair with `/clp:PerformanceSummary /ds` to capture evaluation and task execution. The local reproduction script is `out/cpp14/corrections/measure-candidate.ps1`.

### Windows no-change build follow-up

**F14-6 measurement.** The [build optimization](https://github.com/ocarizr/dark-hephy/commit/031f2aee7c0b344dfcc5013a07d4bdda72da8e99) reduced the pooled no-change median by **8.5%** from the [previous PR head](https://github.com/ocarizr/dark-hephy/commit/d2b1fc7c7e95cd0b103673a5e95e0f70c0d663cf). It still took **74.4% longer** and used **21.0% more parent peak memory** than the [0.6.0 reference](https://github.com/ocarizr/dark-hephy/commit/f856ba0047257afb7e8623ed16eb489c7c8b69cb). All 36 measured builds launched zero C++ compiler, librarian and linker commands.

| Windows x64 Release build | Batch 1 median s | Batch 2 median s | Pooled median s | Pooled range s | Pooled parent peak MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| 0.6.0 reference | 1.752 | 1.665 | 1.735 | 1.626–1.876 | 110.70 |
| 0.6.34 before optimization | 3.376 | 3.198 | 3.308 | 2.943–3.752 | 135.23 |
| 0.6.34 optimized | 3.246 | 3.008 | 3.026 | 2.969–3.725 | 133.97 |

Each batch interleaved six warm no-change invocations per revision on the same v145 host. The second batch reversed the first order. The candidate wall median fell 3.9% in the first batch and 5.9% in the second. The pooled median combines all 12 samples per revision. Peak working set covers the parent MSBuild process and was sampled every 25 ms.

Each Windows project now computes object names for its own sources. Public-header mapping validates each export once and uses the exact names and attributes gathered per directory for that task invocation. Each invocation checks the generated tree and its forwarder contents. These changes leave the source, object, reference and validation requirements in place. A single solution-level include preparation was 1.7% slower across five alternating samples per mode. The tested worker counts, graph build and shared-output copy setting also failed to improve the no-change median. [Object naming](../build/native-objects.props) · [Include-map task](../build/native-include-map.cs) · [MSBuild shared-output documentation](https://learn.microsoft.com/en-us/visualstudio/ide/how-to-change-the-build-output-directory?tabs=cpp)

The two diagnostic runs show 50 include preparations in both 0.6.34 revisions. Aggregate time in the include task fell from 1,306 to 729 ms and from 1,211 to 738 ms. Both revisions made 174 MSBuild task calls and resolved references for 50 projects. The 0.6.0 reference made 65 MSBuild task calls and resolved references for 19 projects. Candidate aggregate time in reference resolution was 37,656–41,573 ms across the two diagnostic invocations, versus 5,136–5,914 ms in the reference. Parallel task totals measure work across nodes. The wall samples above measure user-visible build time.

The ENG-04 CLI rerun used three seven-trial batches per executable with rotated ordering. Candidate versus 0.6.0 wall medians ranged from −7.9% to +0.9%, and peak-memory medians from +0.5% to +5.6%. All startup, check, plan, preflight and package cells stayed within the 10% budget in cold and warm conditions. [ENG-04 timing protocol](milestone-7-eng04-characterization.md#dist-02-performance-reference)

| CLI case | 0.6.0 cold / warm ms | Prior 0.6.34 cold / warm ms | Optimized 0.6.34 cold / warm ms | 0.6.0 → optimized cold / warm peak MiB |
| --- | ---: | ---: | ---: | ---: |
| Startup | 11.55 / 11.17 | 11.61 / 11.10 | 11.07 / 10.68 | 7.52 / 7.52 → 7.56 / 7.55 |
| Check | 12.44 / 11.28 | 12.60 / 12.43 | 12.20 / 10.97 | 7.94 / 7.94 → 8.09 / 8.09 |
| Plan | 14.62 / 13.02 | 14.43 / 12.42 | 13.99 / 12.62 | 8.34 / 8.33 → 8.62 / 8.62 |
| Preflight | 251.93 / 171.41 | 246.33 / 175.12 | 246.23 / 172.99 | 9.01 / 8.75 → 9.48 / 9.24 |
| Package | 114.75 / 108.20 | 114.32 / 112.91 | 105.67 / 106.71 | 9.00 / 8.99 → 9.43 / 9.43 |

The Release build and code analysis passed with zero warnings or errors. Windows parity matched 50 targets, 196 sources, 114 dependencies, 20 archives and 75 standalone headers. All 1,588 forwarders in the 50 Windows build views matched the previous PR head byte for byte. The new fixture verifies that a wrong-case directory and a junction or symbolic link are rejected even after a successful generation. VSTest passed 285 of 296 discovered tests with 11 opt-in skips. Windows pytest passed 767 with 76 skips and 16 known Python warnings, and the offline release suite passed all 70. Linux and macOS projections on Windows matched for Release, Debug and Debug ASan. The Release projections also returned the same 121 ordered source identities, owners and object names per host. [Include validation regression](../python/tests/build_checks/test_native_includes.py)

To repeat the solution comparison, extract the two reference revisions with git archive into short paths, warm all three solutions in the same Visual Studio x64 Developer PowerShell, and retain each solution's output directory. Rotate reference, prior head and candidate in the timed samples. Collect wall time, parent peak working set and normal-verbosity command counts. Use the original 0.6.0 output default and a separate per-checkout OutDir for each 0.6.34 tree. Add /ds and PerformanceSummary to separate diagnostic builds. The ignored out/cpp14/noop-optimization directory contains the local no-op CSVs, diagnostic logs, CLI timing rows and test evidence.

The [CI disposition below](#ci-build-cost-disposition-and-remaining-cpp-14-gates) covers the remaining measured build costs. Keep the matched procedure for later build changes and preserve clean and no-change behavior, source removal and re-addition, include-map validation, parity and link isolation.

### Windows project-reference scheduling follow-up

**F14-6 measurement.** The [scheduling change](https://github.com/ocarizr/dark-hephy/commit/f8fc82d8543c2d302c8887c8230e877fcb046c64) cut pooled no-change wall time by **8.3%** and parent peak working set by **3.25%** from the [previous PR head](https://github.com/ocarizr/dark-hephy/commit/11e6d74c69423d84231803cb33517531a92c812f). In this matched comparison, the 0.6.0 wall gap narrowed from **77.6% to 62.7%** and the peak-memory gap narrowed from **20.3% to 16.4%**. Both metrics remain above the 10% budget.

| Windows x64 Release build | Batch 1 median s | Batch 2 median s | Pooled median s | Pooled range s | Pooled parent peak MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| 0.6.0 reference | 1.920 | 1.893 | 1.908 | 1.784–1.972 | 110.36 |
| 0.6.34 before scheduling change | 3.364 | 3.408 | 3.388 | 3.134–3.585 | 132.77 |
| 0.6.34 after scheduling change | 3.117 | 3.069 | 3.105 | 2.944–3.320 | 128.46 |

The repeated comparison used 12 warm samples per revision with the same rotated and reversed ordering, v145 host, output tracking and 25 ms peak-working-set sampling as the previous follow-up. A separate six-sample-per-mode comparison in the candidate checkout switched only the Visual Studio reference projection. That comparison held the inventory, generated views and outputs fixed. Its median fell from 3.327 s to 3.212 s (3.5%) and from 133.22 to 128.78 MiB (3.3%). All 48 measured builds launched zero C++ compiler, librarian and linker commands. The sampled ranges overlap and the wall improvement is modest.

The command-line solution build retains each ProjectReference and suppresses recursive build and manifest requests for five explicitly registered header-only Utility projects. The solution still schedules all 50 projects and checks all 50 include views. A marked project with sources or outgoing native references stays on the regular build path. Direct project, IDE, design-time and static graph builds use their regular scheduling. [Native target inventory](../build/native-inventory.props) · [Windows reference projection](../build/native-visual-studio.props) · [MSBuild build process](https://learn.microsoft.com/en-us/visualstudio/msbuild/build-process-overview)

MSBuild task calls fell from 174 to 164 in all three diagnostic comparisons. The detailed trace showed 41 to 36 native manifest request tasks and 41 VC project-information request tasks in both trees. Aggregate ResolveProjectReferences time ranged from 38.9–51.9 s before the change and 34.0–37.1 s after it. The aggregate VC project-information target took 1.8–2.2 s before and 3.7–5.1 s after. Both totals include wait time across nodes. The wall measurements remain the basis for assessing the residual. The tested solution orderings, synthetic-reference setting and nested serialization gave smaller or less consistent improvements.

The previous head and candidate each built from empty output directories with zero warnings or errors. The single clean builds took 3:02 and 3:16 respectively while local validation was also in progress. The named provisioning_test solution target rebuilt both missing fixture executables. The 50 generated build views and 1,588 forwarders matched the previous head byte for byte. Windows native parity matched 50 targets, 196 sources, 114 references, 20 archives and 75 standalone headers. Linux and macOS Release, Debug and Debug ASan projections matched on Windows. VSTest passed 285 cases with 11 opt-in skips. Windows pytest passed 769 with 76 skips and 16 known Python warnings, and the offline release suite passed all 70. The final reference regressions cover the ordinary solution path, direct and IDE paths, design-time and static graph builds, and marked projects with their own sources or references. Formatting, release classification and the engineering gate passed with zero blocking findings. [Windows scheduling regressions](../python/tests/build_checks/test_build_parity.py)

To reproduce, archive the previous PR head into a short path, warm the reference and both 0.6.34 revisions using separate outputs, and repeat the no-change procedure above. For the isolated comparison, use the candidate inventory and outputs for both modes and alternate only the two revisions of build/native-visual-studio.props. The local out/cpp14/reference-scheduling directory contains the timing CSVs, clean builds, detailed reference traces and verification logs.

The VC project-information follow-up below traces request timing alongside the wait observed by callers. The [CI disposition](#ci-build-cost-disposition-and-remaining-cpp-14-gates) covers the measured build costs.

### Windows VC project-information wait trace

**F14-6 measurement.** Moving the [five header-only projects](https://github.com/ocarizr/dark-hephy/commit/ab72bb36099972abd6dc87337a5b7e501a0bba01) immediately after the CLI entry reduced the pooled no-change wall median by **12.0%** from the [previous PR head](https://github.com/ocarizr/dark-hephy/commit/d83c20fcdab2b6d03afdc02d21b9381cf7af5700). The matched wall gap to 0.6.0 fell from **65.1% to 45.4%**. The parent MSBuild peak working set rose **2.9%** from the previous head, widening the matched memory gap to 0.6.0 from **16.1% to 19.5%**.

| Windows x64 Release build | Batch 1 median s | Batch 2 median s | Pooled median s | Pooled range s | Median parent peak MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| 0.6.0 reference | 1.924 | 1.849 | 1.900 | 1.710–2.308 | 110.23 |
| 0.6.34 prior solution order | 2.861 | 3.195 | 3.139 | 2.686–3.324 | 128.03 |
| 0.6.34 header-only projects first | 2.650 | 2.841 | 2.763 | 2.528–2.893 | 131.75 |

The two batches interleaved and reversed six warm no-change samples per revision using the same x64 v145 MSBuild and normal-verbosity command logs. Both 0.6.34 modes used the same checkout, solution path, generated views and warmed outputs. Only the project declaration order differed. The wall median fell 7.4% and 11.1% in the respective batches. All 36 timed builds launched zero C++ compilers, librarians or linkers. Parent peak working set was sampled every 25 ms and covers the parent MSBuild process.

A binary-log replay paired each caller MSBuild task with its child GetProjectInfoForReference events using the build event context IDs. In the opening trace, the result_test request took 311.5 ms. Its result child first appeared 241.5 ms after the caller started and completed 1.5 ms later. In a repeated prior-order trace, syntax waited 1,245.4 ms for models, whose child start and finish had the same recorded timestamp. Across the traces, the longest calls spent most of their elapsed time outside the observed child execution span. Those intervals include dispatch, project readiness and return of results. The event timestamps provide the boundaries of those intervals. [MSBuild build and reference scheduling](https://learn.microsoft.com/en-us/visualstudio/msbuild/build-process-overview?view=visualstudio)

| Binary trace case | VC MSBuild calls | Child requests | Aggregate caller task elapsed ms | Aggregate child span ms |
| --- | ---: | ---: | ---: | ---: |
| 0.6.0 reference | 15 | 37 | 250 | 22 |
| Prior order, two matched traces | 41 | 114 | 1,199–6,732 | 36–107 |
| Header-only projects first, two matched traces | 41 | 114 | 1,842–1,871 | 26–38 |

These totals sum concurrent spans. The revised order shifted the longest VC information waits and its two traces fell within the span of prior-order results. The separate performance summaries showed aggregate ResolveProjectReferences time falling from 30.8–34.8 s to about 18.1 s. All 164 MSBuild calls and 50 include-view preparations remained in the diagnostic builds. The measured wall gain applies to the whole solution schedule.

The CLI remains the first solution project. The five header-only prerequisites now follow it, and the other project declarations preserve their relative order. Project GUIDs and configuration entries match the prior solution exactly. The six-sample alternatives screen favored the five-project order over moving nine observed prerequisites or deferring tests. It had the lowest wall median and a smaller parent memory increase than the nine-project order. [Windows solution](../DarkHephy.sln) · [Native inventory](../build/native-inventory.props)

A fresh v145 Release solution build completed with zero warnings and errors and produced both provisioning fixture executables. Windows parity matched 50 targets, 196 sources, 114 dependencies, 20 archives and 75 standalone public headers. Native tests passed 285 cases with 11 opt-in skips. The focused build and synthetic-link regression selection passed 25 cases with one host skip. Formatting, release classification, changelog validation and the engineering gate passed with zero blocking findings.

For reproduction, use the same warmed 0.6.34 output directory and alternate the tracked solution revisions. Use the 0.6.0 archive for the reference, and run diagnostics separately from timed builds. Capture binary logs with ProjectImports=None and correlate TaskStarted, ProjectStarted and ProjectFinished events for this VC target. The ignored out/cpp14/vc-reference-waits directory contains the CSVs, binary traces, event replay and validation logs.

The [CI disposition below](#ci-build-cost-disposition-and-remaining-cpp-14-gates) covers the residual wall and memory cells, including the parent-memory trade-off.

### CI build-cost disposition and remaining CPP-14 gates

**F14-6 · Accepted for Dark Hephy build CI.** The project accepts the measured Windows build wall-time, CPU and memory residuals against 0.6.0 for PR #114. The last matched no-change benchmark measured 2.763 s versus 1.900 s (+45.4%) and parent MSBuild peak working set of 131.75 MiB versus 110.23 MiB (+19.5%). Separate process-tree instrumentation measured 15.86 versus 7.77 CPU-seconds and 1,579.7 versus 491.9 MiB of peak private commit. The larger project graph drives MSBuild work, and compiling the inline C# include-map task in fresh MSBuild nodes accounts for the transient tree-memory peak. This decision covers the measured build cells. The release pipeline builds Dark Hephy for distribution, and worker provisioning installs a pinned GitHub release binary for pipeline execution. [CPU and memory attribution](milestone-7-windows-cpu-memory-attribution.md) · [Last matched no-change comparison](#windows-vc-project-information-wait-trace)

**DIST-02 · Live Unreal runtime check.** Compare the installed 0.6.0 and candidate binaries on the same Unreal worker, using the same Harbor project, Unreal version, pipeline configuration and controlled cache conditions. Record repeated wall-time and peak-memory measurements for the Dark Hephy CLI and the Unreal process tree across preflight, compile, cook and package as applicable. The existing controlled CLI fixtures exercise stand-ins. Real Unreal runtime performance stays in DIST-02 release qualification. [Runtime measurement scope](milestone-7-windows-cpu-memory-attribution.md#what-changed-in-the-running-cli) · [Phase G qualification](milestone-7-engineering.md#phase-g--qualification-and-release)

**F14-4 · Open.** Engineering, QA and affected domain owners still need exact-tree review dispositions for the corrected candidate. Record the manual advisory and semantic reviews, including the CLI output completion and typed UGS receipt diagnostic fixes, and link any required resolution. The PR review history had no submitted reviews at this disposition snapshot. [Owner review criteria](#f14-4--required-evidence--domain-review-of-semantics-and-quality)

**F14-5 · Open.** The [Native health run for the preceding PR head](https://github.com/ocarizr/dark-hephy/actions/runs/52330557129) had passing Linux, quality and release-version jobs. [macOS was cancelled](https://github.com/ocarizr/dark-hephy/actions/runs/52330557129/job/161848237550), and [Windows was still running](https://github.com/ocarizr/dark-hephy/actions/runs/52330557129/job/161848238144) at the snapshot. CPP-14 needs a successful required hosted matrix for the final candidate. [Hosted health criteria](#f14-5--required-evidence--hosted-merged-sha-matrix-incomplete)

The [next Windows run](https://github.com/ocarizr/dark-hephy/actions/runs/52336435793/job/161868334174) failed when the incremental archive regression attempted its first MSBuild invocation inside the standard-user CLI suite. The fixture now runs as a required Windows health step under the native build account, with MSBuild output reported on failure. The standard-user suite continues to exercise the installed CLI and its worker contracts. Local verification passed the required archive fixture and the standard-user wrapper recorded 838 passed, 76 skipped and one deselected fixture. The [macOS job](https://github.com/ocarizr/dark-hephy/actions/runs/52336435793/job/161868334059) was cancelled before any steps were recorded.

## Evidence and revisions

- **Current local** means an audit run in the reusable checkout at the audited source tree. The Windows host was Windows 11 Pro build 26300 x64 on Intel Core Ultra 7 265KF, with Visual Studio Community 18.13.2, MSBuild 18.13.2, MSVC v145 14.52.37025, Windows-targeted Clang 22.1.3, CPython 3.14.3 and pytest 9.2.0. Logs and raw reports referenced by short name are under ignored `out/cpp14/`. The commands below reproduce them. The PR carries the sanitized observations and reproduction commands.
- **Current hosted** means the [main push workflow](https://github.com/ocarizr/dark-hephy/actions/runs/52103459129) checked out `84d1f52`. Windows native and Linux native succeeded, and Ubuntu quality passed engineering, formatting, clang-tidy and ASan. macOS was cancelled before visible steps. Publish was skipped. That exact-SHA workflow is red. [Windows native](https://github.com/ocarizr/dark-hephy/actions/runs/52103459129/job/161109563421) · [Linux native](https://github.com/ocarizr/dark-hephy/actions/runs/52103459129/job/161109563689) · [Ubuntu quality](https://github.com/ocarizr/dark-hephy/actions/runs/52103459129/job/161109604153) · [Cancelled macOS](https://github.com/ocarizr/dark-hephy/actions/runs/52103459129/job/161109563701)
- **Hosted carry-forward** means the successful macOS native job in CPP-13 tested GitHub's merge revision `5d4255a61b2b4d0387b8ff112fa568bc231abe7a` with CPP-12 as the base. The audited merge, the PR head `320dcda` and this tested merge share tree `04cdbb63a0feddc024ba0c9ea1058a3196f91329`; the diff is empty. This establishes native code health for the exact tree with the same workflow, including Apple Clang RTTI-free syntax, Release/Debug/ASan parity (75 standalone headers), and 779 pytest passes with 130 host/optional skips. The main-push cancellation and publication outcome are separate. [Successful CPP-13 run](https://github.com/ocarizr/dark-hephy/actions/runs/52014244315) · [macOS job](https://github.com/ocarizr/dark-hephy/actions/runs/52014244315/job/160909025130)
- **Historical** evidence establishes prior sensitivity, design decisions and baselines. QA-03's macOS hosted job was cancelled. CPP-07, CPP-08 and CPP-12 subsequently passed the full hosted native matrix on their own PR test trees. The PRs inspected had no visible submitted review for QA-03, CPP-12 or CPP-13. Owner sign-off requires a separate review record. [QA-03 hosted baseline](https://github.com/ocarizr/dark-hephy/actions/runs/51117394926) · [CPP-07 hosted](https://github.com/ocarizr/dark-hephy/actions/runs/51314171693) · [CPP-08 hosted](https://github.com/ocarizr/dark-hephy/actions/runs/51328011570) · [CPP-12 hosted](https://github.com/ocarizr/dark-hephy/actions/runs/51626102567)
- **Projected** Linux/macOS MSBuild runs on Windows are configuration evidence. The audit evaluated Release, Debug and Debug ASan for both, getting 27 targets, 121 sources, 111 registered headers of all kinds, 63 edges and 20 archives for each. The native Unix jobs above supply the build and test evidence. **Controlled** engine, publication and provisioning fixtures use local stand-ins. They establish application contracts under those inputs.

```powershell
git rev-parse '84d1f52^{tree}' '320dcda^{tree}' '5d4255a61b2b4d0387b8ff112fa568bc231abe7a^{tree}'
git diff --exit-code 84d1f52 5d4255a61b2b4d0387b8ff112fa568bc231abe7a
git ls-remote origin refs/tags/v0.6.0
# Evaluate only. Run for both hosts with Release, Debug and Debug with Sanitize=true.
dotnet msbuild build/native.proj -t:Plan -p:Host=linux -p:Configuration=Release -getItem:BuildTarget,BuildSource,BuildHeader,BuildEdge,Archive,LinkArchive
```

## Phase F handoffs

| Handoff | Reconciled at the audited tree | Verdict |
| --- | --- | --- |
| CPP-01 `5dc633f` → CPP-02 `a610d0c` → CPP-03 `8da5c6f` → CPP-04 `9877b0f` | QA-03 had 590 tracked paths. Replayed the published move tables at their stage trees and reconciled 651 tracked paths at CPP-13 with zero case-folded collisions. The current table has 73 inherited public keys. CPP-06 retired SourceProof and CPP-08/12 added Result and publication metadata, for 75 exports. All 137 private move targets existed at CPP-04. CPP-11 deliberately consolidated three paths (`identity_evidence.cpp`, `identity_evidence.hpp` and `publication_stage.hpp`); the other 134 remain. All 73 test/Python moves remain. See layout and headers in the scorecard for include generation, IDE and discovery evidence. [CPP-01](https://github.com/ocarizr/dark-hephy/pull/101) · [CPP-02](https://github.com/ocarizr/dark-hephy/pull/102) · [CPP-03](https://github.com/ocarizr/dark-hephy/pull/103) · [CPP-04](https://github.com/ocarizr/dark-hephy/pull/104) · [Inventory](cpp-01-migration-inventory.md) | **Verified** for paths, evaluated IDE setup, interactive navigation and tests. |
| CPP-05 `b187085` → CPP-06 `19c5923` → CPP-07 `31888fa` | The retired proof has no production/test reference or public registration. Typed optional snapshots carry package evidence; Editor uses scoped summary/full evidence with checked full access at resumption, build and export. Engine, storage, ZIP and platform virtual contracts remain, with construction of concrete product adapters in startup. Verified mode, ABI and isolation below. [CPP-05](cpp-05-rtti-audit.md) · [CPP-06](https://github.com/ocarizr/dark-hephy/pull/106) · [CPP-07](cpp-07-production-rtti.md) | **Verified** for the tested tree. |
| CPP-08 `94493a5` | Single header-only C++20 target and canonical `<result/result.hpp>`. Checked access borrows from lvalues, inactive alternatives return null, and both forms are nodiscard. The value type accepts move-only payloads, fixes the alternative at construction and deletes assignment. Execution's domain report is distinct from the shared error transport. Provisioning's former `Error` class is gone. Visual Studio rendered the state and code views for both shared Result forms and Error. [CPP-08](cpp-08-result-contract.md) | **Verified** for the sampled runtime Natvis, compiler and MSTest contract. |
| CPP-09 `5509388` → CPP-10 `b4882bb` → CPP-11 `996fe3e` → CPP-12 `0bf8e21` | Core parser, binder, build and plan return typed errors and retain spans and sequencing. Platform and providers use checked effect results. Observation and policy outcomes such as optional absence, unknown cleanliness, unsupported capability and native exit remain domain data. Artifact and downstream callbacks use checked checkpoints. Execution separates native exit, evidence and first typed fault. Temporary Language/Artifact/UGS and result-to-exception bridges were retired. Remaining end-to-end failures are listed below. [CPP-09](cpp-09-core-results.md) · [CPP-10](cpp-10-platform-dependency-results.md) · [CPP-11](cpp-11-artifact-adapter-results.md) · [CPP-12](cpp-12-command-execution-results.md) | **Failed** for owned I/O and a remaining provider boundary. |
| CPP-13 `84d1f52` | Zero explicit production throws, eight reviewed dependency catches, 23 explicit noexcept sites and zero engineering debt and exception records. Syntax checks and compiler probes enforce their documented scope. A green source check coexists with two reproduced failures beyond its current patterns. [CPP-13 enforcement and handoff](cpp-13-explicit-errors.md#cpp-14-handoff) | **Failed** for the explicit-I/O acceptance criterion. |

## Audit scorecard at 0.6.33

Here **verified** applies to the stated gate and evidence scope. **Failed** means the observed behavior missed the requirement. **Unverified** means evidence or required review remains open. Candidate release and live qualification are pending separately.

| Gate | Expected | Observed and status |
| --- | --- | --- |
| Architecture and ownership | No disallowed edges, private crossings, provider or host leakage; negative fixtures and a reviewed composition root | **Failed** on provider vocabulary crossing a shared Platform boundary (F14-2). The release checker found zero graph/visibility violations. Reviewed `startup.cpp` construction, six command ports, scoped virtual providers, test-only adapter wiring and the actual synthetic link read set. Negative fixtures cover owner/case/direct edge, conditional native leakage, private/test support and references/cycles. Owner review remains open (F14-4). [Rules and limits](engineering-quality.md#architecture-enforcement) · [Composition root](../src/darkhephy/private/startup.cpp) |
| Size, complexity and duplication | All scoped files measured, zero hard findings or exceptions and documented owner dispositions | **Unverified** for manual disposition (F14-4). Committed release check measured 559 files, 1,138 advisories, zero legacy identities, zero exception records and zero blocking findings. Both registers are empty. Tests exercise exact callable-body clones and size and complexity limits. Renamed/partial and cross-language duplication require manual review. [Coverage](engineering-quality.md#counting-and-coverage) |
| Formats, generated includes and headers | Formatter and spacing pass; independently compile every public header and validate visibility, build/IDE mapping | **Verified**. Formatter exit 0. Windows and both native Unix jobs compiled 75 headers in isolation with the appropriate public view. CPP-02 generated forwarders use target/configuration keys. Local preparation and VS design-time evaluation succeeded. Production has its own private root; explicitly registered test subjects add white-box access. Artifacts shared support is exposed only to the Artifacts, Directory and HTTP MSTest targets. Include fixtures exercise simultaneous publication, changed membership and rejected forwarders. The Visual Studio check followed the generated Debug forwarder to the tracked header. [Naming and includes](naming-and-includes.md) · [Native include fixtures](../python/tests/build_checks/test_native_includes.py) |
| Native parity and compiler mode | Shared project/source/edge/archive inventory across real hosts, correct compiler and ABI modes, all deltas accountable | **Verified** for the code tree; exact-SHA hosted status open (F14-5). Local v145 Release analysis rebuilt with 0 warnings/errors and reported 0.6.33. Parity reconciled 50 Windows targets, 196 sources, 114 edges, 20 archives and 75 standalone headers with real compiler, analysis, link and librarian evidence. Native Linux and tree-identical native macOS reconciled 27/121/63/20 and 75 headers. Windows production is `/GR- /EHsc`, Linux `-fno-rtti -fexceptions`. The approved Darwin ABI uses `-frtti -fexceptions` for linked builds and a distinct `-fno-rtti` source/header syntax gate. On Windows repo-owned test/fixture callers share the production mode when linking those objects. Standalone controls opt into test-only modes where intentionally testing RTTI or throwing. Parity verified checked virtual/variant/callback behavior, typed catch and unwinding across compiled code, system-library filesystem exception ABI, and rejected intentional casts and discarded Result forms. Declared host deltas cover Windows test/fixture DLLs, Win32 adapters and POSIX implementations. [CPP-07 build policy](cpp-07-production-rtti.md) |
| Native MSTest | All owning Release DLLs, discovery reconciles with pass and explicit optional outcomes | **Verified**. Fresh local VSTest discovered 292 from 21 DLLs; TRX has 281 passed, 11 not executed, and zero failed/blocked. The 11 require an opt-in worker, mounted store/HTTP, real engine/P4, or ZIP64 prerequisites, or are wrapper-owned tests invoked separately. Hosted Windows found the same total with 276 passed and 16 opt-in skips in its environment. The synthetic DLL read set contained Application, Artifacts, Build Specification, Content Policy Contracts, Environment Contracts, Execution, Language, Syntax and Workflow, with zero Unreal link inputs. [QA-02 isolation](milestone-7-qa02-conformance.md#build-and-isolation) |
| Pytest and qualifications | Current compatible suite and documented skip reasons per native binary; distinguish optional, blocked and completed | **Verified** for controlled coverage. Windows collected 909; local passed 764 with 75 skips and 16 existing Python 3.14 deprecation warnings in the Perforce source helper, plus 70 offline release-check passes in a separate process. Exact hosted Windows passed 834 with 75 skipped. Linux exact SHA and macOS same-tree PR each passed 779 with 130 platform-specific or opt-in skips. Tests exercised unrequested/blocked/completed reporting. The normal Windows pass excludes separately run performance characterization. Requested live vendor or host jobs are tracked separately. [ENG-05 reporting](milestone-7-eng05-qualification.md#run-qualification) |
| Sanitizer and static analysis | Passing ASan with applicable tests and clean warnings-as-errors/static checks | **Verified** for the required code checks. Exact Linux quality ran clang-tidy then the Debug ASan binary with 779 pytest passes and 130 skips. Local v145 analysis and exact hosted Windows analysis passed; exact Windows Debug and Release ASan build/parity passed. Tree-identical macOS Debug ASan built and passed parity, with normal CLI pytest run on its Release binary. The matching sanitizer configuration coverage is reflected in the verification record below. [Health commands and required checks](../.github/workflows/health.yml) |
| Natvis | Schema, exactly one shared registration, representative compact/expanded Visual Studio review and redaction | **Verified**. Local schema validated 131 types. Parity evaluated one shared registration per native project. Current pytest verified summary guards and restricted expansions. QA-03 saw working compact/expanded views on the prior types. The current VS run observed compact and expanded views for the changed types and confirmed the sampled payload and diagnostic markers stayed hidden. [QA-03](milestone-7-qa03-quality.md#visual-studio-debugger-observations) · [Static tests](../python/tests/build_checks/test_natvis.py) |
| Compatibility and conformance | Baseline behavior/diagnostics, both formats, receipt schemas, authorized deltas, QA-01 and QA-02 | **Verified** within controlled coverage; command failure gap separately blocks explicit I/O. ENG-04 passed six against the retained hashed 0.6.0 executable and six on the rebuilt candidate. Corpus covers plan, invalid language/spans, CLI streams/exits, environment/setup, controlled package and directory receipt/replay. The baseline's empty Smoke report acceptance is the explicit QA-01 behavioral delta. Focused candidate run passed 69 including 21 parametrized Automation cases (pass, absent/log mismatch, malformed/zero/failed/incomplete and nonzero child exit) and synthetic/controlled production substitution and provenance. Source cleanliness and optional reporting are the other tracked authorized changes. [ENG-04](milestone-7-eng04-characterization.md) · [QA-02 conformance](milestone-7-qa02-conformance.md) |
| Manual review and performance | Same-host/toolchain repeated 0.6.0 comparison, causes or disposition for every regression >10%, domain review | **Historical status at 0.6.33.** Manual review remains open. The 0.6.34 [CI disposition](#ci-build-cost-disposition-and-remaining-cpp-14-gates) covers the measured F14-6 build residual. [ENG-04 performance protocol](milestone-7-eng04-characterization.md#dist-02-performance-reference) |
| Live qualification and release | Release candidate, real UE products and receipts, independent delivery readback and supported-host qualification | **Unverified / DIST-02 pending** by design. This audit tested 0.6.33 and controlled fixtures. The live work and actual release candidate remain separately scoped below. |

### Reproduce the local engineering and regression runs

Run in an x64 Visual Studio 2026 Developer PowerShell from the repository root. Commands assume the checked-in requirements are already installed and `out/cpp14` exists. The native and Python reports retain per-case outcomes and skip reasons. Review the native link read set under `out/windows-x64/Release/obj/synthetic_engine_test`.

```powershell
msbuild DarkHephy.sln /t:Rebuild /m:6 /nr:false /p:Configuration=Release /p:Platform=x64 /p:RunCodeAnalysis=true /fl '/flp:logfile=out/cpp14/msvc-release.log;verbosity=normal'
msbuild build/prepare-includes.proj /t:PrepareNativeIncludes /p:Configuration=Release /p:Platform=x64
msbuild build/cli.vcxproj /p:Configuration=Release /p:Platform=x64 /p:DesignTimeBuild=true /getItem:ClInclude,Natvis /getProperty:NativeIncludeDirectory
py python/build/native_parity.py --msvc-analysis --report out/cpp14/windows-parity.json
py -m python.engineering.check_engineering --base 0bf8e21 --revision 84d1f52 --release
py -m python.formatting.check_format
$suites = (Get-ChildItem out/windows-x64/Release/*_test.dll).FullName
$runner = (Get-Command vstest.console.exe).Source
& $runner /ListTests @suites
py python/tests/build_checks/run_native_tests.py --runner $runner --report out/cpp14/mstest.trx @suites
$env:DARKHEPHY_BINARY = (Resolve-Path out/windows-x64/Release/darkhephy.exe).Path
$env:DARKHEPHY_TEST_VSTEST = $runner
py -m pytest --collect-only -q python
py -m pytest python --ignore=python/tests/release_checks -rs --junitxml=out/cpp14/pytest.xml
py -m pytest python/tests/release_checks --junitxml=out/cpp14/release.xml
py -m pytest python/tests/characterization/test_characterization.py python/tests/cli/test_engine_conformance.py python/tests/cli/test_cli_unreal_execution.py python/tests/build_checks/test_synthetic_link_isolation.py python/tests/build_checks/test_natvis.py --junitxml=out/cpp14/regression.xml
```

Use the same focused characterization command with only `test_characterization.py` and `DARKHEPHY_BINARY` set to the retained 0.6.0 executable. Its SHA-256 matched the ENG-04 record (`1FD65113C71B71B9D1538B5CE1680EBA33A783FCC7B7260BB619FC74293D677A4`). The rebuilt audit executable hash was `9BC27AB91B1B75AE8177471E0C0960DD1A87019EC16C724D389B3CFF22E57142`.

Local native Windows Debug, native Linux/macOS and whole-solution Windows ASan were covered by the linked hosted evidence. Native Unix checks relied on the linked hosted jobs. The hosted scorecard verifies Ubuntu analysis/ASan and macOS deployment target 14.0; the local Unix plans exercise only evaluation. The current Windows hosted ASan tests are parity/compiler probes; broad Windows ASan test execution is historical from QA-03/CPP-07 unless repeated on the audit tree in the verification below.


## Visual Studio verification

The first audit attempt stopped at the Windows lock screen. After the desktop was unlocked, Visual Studio 2026 Community 18.13.2 and v145 14.52.37025 paused at `__debugbreak()` in a disposable x64 Debug executable. It used the unchanged audited headers and embedded the registered `build/DarkHephy.natvis` in the PDB. The fixture used invented values only. [Historical QA-03 observations](milestone-7-qa03-quality.md#visual-studio-debugger-observations) · [CPP-08 handoff](cpp-08-result-contract.md#natvis)

| Fixture | Compact text observed in Locals | Normal expansion observed |
| --- | --- | --- |
| Shared value success | `Success (value)` | `Has value = true` |
| Shared value failure | `Failure (NotFound (2))` | `Has value = false` and `Error code = NotFound (2)` |
| Shared void success | `Success (void)` | `Succeeded = true` |
| Shared void failure | `Failure (Cancelled (5))` | `Succeeded = false` and `Error code = Cancelled (5)` |
| Standalone Error | `Error (IoFailure (4))` | `Code = IoFailure (4)` |
| Summary Editor stamp | `{ index=0, value=Code CL 17 at stream CL 21 }` | `Observation` with index 0 and the summary changelists |
| Full Editor stamp | `{ index=1, value=Code CL 29 at stream CL 37 }` | `Observation` with index 1 and the active source. Expanding that value showed the unavailable Project snapshot, Engine import and invented digest. |
| Editor bundle with absent source | `"fixture-editor".zip from build step 1` | `Game target = nullopt` and `Source = nullopt` |
| Failed Execution | `"fixture-run" (Windows (0)) Failed (1)` | `Exit code = 3` and empty `Steps` |
| Failed Provisioning | `Failed (3)` | `Exit code = 47`, `Verification = nullopt`, and `Recovery state = nullopt` |
| Passing Smoke | `3 passed` | `Passed (1)`, three executed tests, and the invented report and log paths |
| Unverified Smoke | `Unverified Smoke evidence` | `Unverified (0)`, zero executed tests and empty paths |

The sampled summaries and normal children hid the invented Result payload, error messages, Editor branch, Execution failure message, and Provisioning diagnostics. The Editor stamp's nested STL variant supplied its standard explicit `[Raw View]` option, which was left collapsed. The active source value used the restricted domain visualizer. The sampled custom Natvis expressions inspect fields without calling debuggee functions.

For the debugger run, build the ignored `out/cpp14/natvis-fixture.cpp` with the generated Release `darkhephy` include view and `cl /std:c++20 /EHsc /GR- /Zi /Od /MTd`, then link with `/DEBUG:FULL /NATVIS:build/DarkHephy.natvis`. Open the fixture EXE as a Visual Studio project, run to `__debugbreak()`, and expand the rows in Locals. The audited fixture executable SHA-256 was `D368A6387B7EFB9D83CCAB82EE4F01D9BBEC10BE8CE5047540B7A65AC705EA3A`.

For IDE navigation, `msbuild build/prepare-includes.proj /t:PrepareNativeIncludes /p:Configuration=Debug /p:Platform=x64` succeeded. In the CLI project's [command_line.cpp](../src/cli/private/command_line.cpp#L7), F12 on `<models/version.hpp>` opened the generated Debug x64 CLI forwarder. F12 on its relative include opened the tracked [src/models/public/version.hpp](../src/models/public/version.hpp). Both editor paths were confirmed and the navigation was read-only.

The runtime Natvis and navigation checks passed. The focused Natvis suite passed all 19 tests again. Engineering and QA owner review remains pending under F14-4.

## Original findings and closure criteria

### F14-1 · High · CLI can report success for failed output

[CLI dispatch](../src/cli/private/command_line.cpp) writes version and help, dispatches command effects and checks stream state at return. [Presenter status](../src/cli/private/render_names.hpp) also reads state without flushing. [Production startup](../src/darkhephy/private/startup.cpp) supplies buffered `std::cout` and returns the status to the operating system. Short output can still be buffered when that status is selected.

A v145 x64 fixture linked against the rebuilt CLI archives called the public command entry with `--version` and an output stream whose buffer accepts writes but returns `-1` from `sync()`. Expected exit 3 with a write diagnostic. Actual `exit=0 checked_syncs=0 bad_after_flush=1 bytes=17 diagnostic_bytes=0`. This exercises a delayed stream failure with no device configuration, and differs from a stream already in a failed state during insertion. The production command owns the output success condition.

1. CLI owner adds a failing native regression using the fixture below and an ordinary successful buffer as a control. Include help and one short text or JSON command. Exercise immediate write failure and delayed sync failure separately.
2. CLI and Application owners establish the checked final-output boundary on success and preserve the original command failure when rendering or flushing its diagnostic also fails. Keep the agreed code and stream mapping, redaction, and ordinary output bytes. Review streaming run events and config output for effects that rely on an early write.
3. Close after the controlled failure returns the documented nonzero I/O exit and writes the diagnostic to an available error stream, successful commands preserve ENG-04 streams and exit codes, and native CLI plus all-host controlled regressions pass. The engineering owner verifies the regression belongs to the required health path.

Minimal test fixture using the public CLI header. Build it in ignored scratch with the Release CLI target's generated include view, the Release archive dependency list and the same x64 v145 C++20/CRT settings as the test target. Invoke `probe.exe`. In the audit fixture exit zero means the defect was reproduced.

```cpp
#include <cli/command_line.hpp>
#include <iostream>
#include <sstream>

struct RejectFlush : std::stringbuf
{
    int calls = 0;
    int sync() override { ++calls; return -1; }
};

int main()
{
    RejectFlush buffer;
    std::ostream out(&buffer);
    std::ostringstream err;
    const std::string args[]{"darkhephy", "--version"};
    const int code = dh::cli::command_line(args, {}, out, err);
    const int before = buffer.calls;
    out.flush();
    std::cout << code << ' ' << before << ' ' << out.bad() << ' ' << err.str().size() << '\n';
    return code == 0 && before == 0 && out.bad() && err.str().empty() ? 0 : 1;
}
```

### F14-2 · Medium · Platform metadata errors carry Unreal policy into UGS

[`dh::platform::read_metadata`](../src/platform_contracts/public/bounded_metadata.hpp) owns a generic file read and embeds Unreal wording in its size, I/O and close errors. [`pinned_receipt`](../src/ugs/private/receipts.cpp) calls it and propagates the result verbatim to both UGS resume paths. Platform supplies portable file effects under the ownership matrix. The provider owns the interpretation and message for this receipt. The typed error is checked and stops the next effect, but the operator is directed to the wrong domain.

Reproduced on Windows with a canonical local receipt outside the source and run roots. Write one byte at offset `16 * 1024 * 1024` so the file is one byte over the reader's limit. Call `dh::ugs::detail::pinned_receipt(sourceRoot, runRoot / "out", receipt, "")` from an owning fixture linked to the Release UGS archive. The read fails before digest comparison. Expected a bounded UGS receipt failure. Actual `InvalidInput` and `Unreal metadata exceeds the read limit`. The source is in `out/cpp14/ugs-diagnostic-probe.cpp` locally.

1. Platform Contracts, UGS, Unreal and Source owners agree the generic file operation, limits and caller context. Keep stable-read, byte-limit, close status and redaction behavior.
2. Put provider diagnostic context at the consumer boundary and preserve the existing Unreal diagnostics where they form part of its public behavior. Check UGS Editor and application resume, and review Perforce's intentionally redacted projection.
3. Add native tests for over-limit and unreadable retained UGS receipts and a successful pinned receipt. Close when both UGS resume paths return a correctly attributed typed error without build, reuse or publication on failure, the normal fixture still replays, and the Unreal characterization and architecture gates pass.

### F14-4 · Required evidence · Domain review of semantics and quality

The release engineering gate leaves 1,138 preferred-limit advisories. These are outside its hard thresholds, but the scorecard separately requires a documented review of above-preferred values, actionable duplicates and manual cross-domain semantics. QA-03's owner review was pending. The audited timeline did not supply current owner dispositions. The architecture checker cannot infer the meanings of unrelated types, diagnostics or dependency calls, as F14-2 illustrates. Engineering reviewed representative ordinal planning and execution, composition, typed evidence, cancellation and uncertain-commit paths here. That review does not substitute for the owning approvals.

1. Engineering exports the current advisory inventory grouped by owner and responsibility. Each owning reviewer records accepted cohesive cases and actionable cases, with exact paths and reasons. Review repeated fragments, renamed/cross-language policy, and private/OS contracts in addition to exact duplicate bodies.
2. Engineering and QA route F14-1 and F14-2 to their owners. Reconcile the remaining I/O survey, including native errors and cleanup, optional/error projections, template/variant/pointer invariants, and checked callbacks. Record intentionally best-effort cleanup and stable rollback/retry behavior at each affected boundary.
3. Close when every required owner and a reviewer link exact-tree dispositions, all actionable violations have resolved follow-up evidence, the zero-debt release gate is green, and representative failed-effect, retained first failure, retry, no-follow-on and redaction tests pass.

### F14-5 · Required evidence · Hosted merged-SHA matrix incomplete

The corrected 0.6.37 candidate has its own hosted qualification record. F14-5 remains **OPEN / BLOCKED**.
[M7-QUAL-02 exact-commit evidence](milestone-7-exact-commit-health.md)

Build and Release owners should retain the exact-SHA macOS cancellation record and the tree-identical passing PR job. The latter is sufficient code-tree evidence for macOS parity, ABI and CLI behavior. Required hosted main health as a whole still lacks a successful result. The audit found no macOS job log for the cancelled run and assigns no failure cause.

1. Build owner confirms the cancellation cause with the available runner/Actions records, then verifies the macOS native lane on the exact candidate requiring sign-off. Check Release and Debug, RTTI-disabled syntax, ABI exception control, ASan build/parity and CLI counts.
2. Close with a successful required macOS result for that SHA and exact checkout, and a reconciled three-host health result alongside already-passing Windows, Linux and quality. Any code correction needs a fresh matrix. This is a health-evidence item and confers no release-host qualification.

## Result and exception reconciliation

The census uses the CPP-08 lexer and syntax-tree agreement check against archived Git bytes. The historical report regenerated byte-for-byte. Its Markdown renderer expects the original owner list and raises `StopIteration` on current `src/result`. The census below used the same `native_sources` and `exception_sites` functions directly to count and list current sites, independent of the CPP-13 allowlist. The direct census covers the new Result owner while preserving the historical report.

| Merged production revision | Throw/rethrow | Catch | Try | Explicit noexcept |
| --- | ---: | ---: | ---: | ---: |
| `31888fa`, CPP-08 audit base | 738 | 84 | 72 | 13 |
| `94493a5`, shared Result | 738 | 84 | 72 | 24 |
| `5509388`, core migration | 646 | 89 | 77 | 24 |
| `b4882bb`, platform/dependencies | 465 | 80 | 69 | 23 |
| `996fe3e`, artifacts/adapters | 123 | 31 | 23 | 23 |
| `0bf8e21`, commands and execution | 0 | 8 | 8 | 23 |
| `84d1f52`, enforcement | 0 | 8 | 8 | 23 |

There are no production uses of `exception_ptr`, `current_exception`, `rethrow_exception` or the old result-to-exception include. There is one canonical C++20 Result definition. The unit test and parity controls cover active value/void, checked observation, conditional construction, discarded value and void forms, and deliberately throwing test-only controls. Production exceptions remain enabled for C++ dependency translation and unwinding.

### Reviewed catch sites

| Site | Checked dependency and disposition |
| --- | --- |
| [CLI `argument_path`](../src/cli/private/command_line.cpp#L232) | Native UTF-8 path construction can fail. `filesystem_error` becomes `IoFailure` at argument conversion. |
| [CLI `display_path`](../src/cli/private/render_names.hpp#L17) | Generic/native UTF-8 encoding uses the appropriately selected filesystem conversion; its specific encoding error becomes a CLI diagnostic. |
| [CLI `native_display_path`](../src/cli/private/render_names.hpp#L30) | Native narrow conversion preserves the existing presentation contract. The matching encoding error becomes `IoFailure`. |
| [Platform `path_from_utf8`](../src/platform_contracts/public/paths.hpp#L18) | UTF-8 validation precedes path construction. The host encoding error is projected as `IoFailure` with code context. |
| [Platform `path_to_utf8`](../src/platform_contracts/public/paths.hpp#L31) | Native-to-UTF-8 conversion returns owned bytes or `IoFailure`. |
| [Platform `generic_path_to_utf8`](../src/platform_contracts/public/publication_paths.hpp#L17) | Generic UTF-8 conversion preserves separator semantics for publication. Catch maps its encoding failure. |
| [Git `scratch_name`](../src/git/private/workspace_inputs.cpp#L17) | Random-device construction and draws may throw `std::runtime_error`. The boundary returns a fixed `Unavailable` diagnostic. Formatting sits outside the handler. |
| [Unreal `manifest_text`](../src/unreal/private/build_evidence.cpp#L48) | Bounded UTF-16 manifest path decoding catches the dependency encoding failure. The separate checked UTF-8 conversion follows it. |

The CLI/Platform standard path conversions have no error-code overload. Local string and result construction can also allocate inside the protected regions, and these handlers do not catch allocation failure. CPP-13 verifies one typed handler with a direct failure return, exact callable/path/tokens and reviewed scope. The review found no internal exception adapters or catch-all path.

### Reviewed noexcept sites

| Site(s) | Individual guarantees |
| --- | --- |
| [Models declaration](../src/models/public/legacy/host_target.hpp#L6), [Windows definition](../src/platform_services/private/effects_windows.cpp#L19), [POSIX definition](../src/platform_services/private/effects_posix.cpp#L16) | Each host query returns a compile-time enum literal and the declarations match. |
| [Platform cancellation declaration](../src/platform_contracts/public/effects.hpp#L17), [Windows](../src/platform_services/private/effects_windows.cpp#L55), [POSIX](../src/platform_services/private/effects_posix.cpp#L57) | Matching signatures and a nonthrowing relaxed atomic load or signal flag read, respectively. |
| [Credential clearing declaration](../src/platform_contracts/public/network_logon.hpp#L18), [Windows](../src/platform_services/private/network_logon_windows.cpp#L106), [POSIX](../src/platform_services/private/network_logon_posix.cpp#L16) | Matching signatures. Windows uses span access and a native clear; POSIX iterates and stores through volatile memory. |
| [Discard open file](../src/platform_contracts/public/windows_files.hpp#L258), [handle deleter](../src/platform_services/private/windows_handle.hpp#L9), [staging handle move](../src/provisioning/private/setup_staging_windows.hpp#L33) | Best-effort native discard and release do not introduce a C++ throw; separate checked paths own commit and the primary outcome. Move exchanges the handle and sentinel. |
| [Result construction](../src/result/public/result.hpp#L24) | `Error` moves its already-constructed default-allocator string. Forwarded `success(Args...)` and private in-place construction condition the guarantee on the exact selected alternative and argument categories. Void success constructs `monostate`. Failure moves the owned Error into storage. Argument construction remains outside each guarantee. |
| [Result observation](../src/result/public/result.hpp#L74) | `has_value` reads the index. Boolean conversion delegates to it. Both lvalue `value_if` overloads and both lvalue `error_if` overloads use nonthrowing `get_if`. Temporary access is deleted. |

The current enforcement tests represent raw/macro throws, forbidden dependency transport, review fingerprints, noexcept, Result discards and guard patterns, filesystem overloads and stream handling. Review still owns aliasing, cross-function propagation, overload resolution, callback presence, native status and short I/O, destructor-only cleanup and template instantiations. Manual tracing sampled Platform reads and Windows PE inspection, fallible Application input, source snapshots and provisioning receipt recovery, UGS pinned reuse, Directory/HTTP commit/readback and Execution first-failure/stop behavior. Some optional and best-effort projections are intentional. F14-1 and F14-2 are observed contract failures outside the automated patterns.

```powershell
py -m python.engineering.exception_sites 31888fa --output out/cpp14/cpp08-replay.md
git diff --no-index docs/cpp-08-exception-sites.md out/cpp14/cpp08-replay.md
git grep -n -w -E 'dynamic_cast|typeid|type_info|type_index|dynamic_pointer_cast|bad_cast|any_cast|get_deleter|target_type|SourceProof|exception_ptr|current_exception|rethrow_exception' 84d1f52 -- src tests build
```

For a revision-independent census, run the following from the checkout root with the pinned engineering dependencies, setting `rev` to each revision in the table. Expected on `84d1f52` are zero throw sites, eight tries and catches, and 23 explicit noexcept entries. A keyword-only listing is insufficient for both preprocessor and literal cases.

```python
from collections import Counter

from tree_sitter import Language, Parser
from python.engineering.exception_sites import CPP, exception_sites, native_sources

rev = "84d1f52"
parser = Parser(Language(CPP.language()))
counts = Counter()
for path, source in native_sources(rev):
    if path.startswith("src/"):
        for site in exception_sites(parser, source):
            counts[site.kind] += 1
            print(path, site.line, site.kind, site.scope)
print(counts)
```


## Supplemental local verification

- The focused engineering/build selection passed 182 with seven skips. Five platform fixture skips and one native linker-read skip came from the absence of a selected binary in that process. Those cases ran against the Release binary in the full and focused passes. The seventh case requires a native Unix toolchain and is exercised by the hosted Unix lanes. [Policy fixtures](../python/tests/engineering_checks/test_explicit_errors.py) · [Build checks](../python/tests/build_checks)
- A fresh v145 Windows Release AddressSanitizer build of the owning `result_test` project ran six tests with zero skips or failures. The whole-solution Windows instrumented build and parity came from exact hosted health. Local clang-tidy was not repeated because exact hosted Linux ran the required analysis against the same tree and inventory, and local MSVC code analysis covered the Windows solution. [Static-analysis and sanitizer jobs](../.github/workflows/health.yml)
- A separate optional run of ZIP interoperability/readback, interrupted publication and the local directory interruption/competing-publisher fixture passed four. Two ZIP64 cases, the retained live UGS receipt and the mounted-directory variant stayed skipped. All operations in the optional run used disposable local data. [ZIP fixtures](../python/tests/artifacts/test_verified_zip.py) · [Directory worker fixture](../python/tests/artifact_qualification_checks/test_directory_worker_qualification.py)
- The Visual Studio verification above records the successful unlocked repeat of the initial Natvis attempt.

```powershell
py -m pytest python/tests/engineering_checks python/tests/build_checks -rs --junitxml=out/cpp14/gates.xml
$asan = (New-Item -ItemType Directory -Force out/cpp14/windows-asan).FullName
msbuild build/result_test.vcxproj /m:2 /p:Configuration=Release /p:Platform=x64 /p:EnableASAN=true "/p:OutDir=$asan/"
py python/tests/build_checks/run_native_tests.py --runner $runner --report out/cpp14/windows-asan-result.trx "$asan/result_test.dll"
$env:DARKHEPHY_QUALIFY_VSTEST = $runner
$env:DARKHEPHY_QUALIFICATION_OUT = (New-Item -ItemType Directory -Force out/cpp14/local-fixtures).FullName
py -m pytest python/tests/artifacts/test_verified_zip.py python/tests/artifact_qualification_checks/test_directory_worker_qualification.py -rs
```


## F14-6 · High · Same-host CLI and Windows incremental performance

**Open.** The reference is the confirmed `v0.6.0` commit `f856ba0047257afb7e8623ed16eb489c7c8b69cb`. Its rebuilt executable was `C1C7962F847B2F3439C0D7CA8A3F3427B166BE31CA611C765DBE2142B1570C07`. The matching plain Release candidate was `0251284B027443FFE587DB65F6860024D61F78A42A3EDB70399E3B02C6ADF673`. Both used the same current v145 toolchain and Release x64 build on the Windows host listed above. Candidate plain Release rebuild was isolated in its own ignored output directory. The separate code-analysis build remained the source of the primary Windows validation evidence.

The ENG-04 CLI fixture ran in three seven-trial batches per version, alternating which executable ran first in each pair. Cold means the first command invocation in a fresh trial fixture; warm means a new CLI process repeats the command with a fresh output directory and reusable fixture products. Wall time includes controlled Python stand-ins. Peak working set is sampled for the CLI process only. No host cache flush or system changes were used. Raw samples are in local `paired-*.jsonl`.

| Command | Condition | 0.6.0 median ms | 0.6.33 median ms | Wall change | 0.6.0 → 0.6.33 peak MiB |
| --- | --- | ---: | ---: | ---: | ---: |
| Startup | Cold | 24.35 | 27.29 | **+12.1%** | 7.41 → 7.44 |
| Startup | Warm | 23.06 | 26.36 | **+14.3%** | 7.40 → 7.45 |
| Check | Cold | 20.26 | 24.80 | **+22.4%** | 7.82 → 7.97 |
| Check | Warm | 18.64 | 19.11 | +2.5% | 7.81 → 7.96 |
| Plan | Cold | 21.62 | 22.89 | +5.9% | 8.21 → 8.52 |
| Plan | Warm | 20.33 | 22.13 | +8.9% | 8.21 → 8.52 |
| Preflight | Cold | 387.47 | 413.85 | +6.8% | 8.88 → 9.40 |
| Preflight | Warm | 242.57 | 322.83 | **+33.1%** | 8.65 → 9.14 |
| Package | Cold | 158.53 | 166.03 | +4.7% | 8.88 → 9.26 |
| Package | Warm | 155.43 | 161.92 | +4.2% | 8.88 → 9.27 |

The first comparison, with the analysis-built candidate, had 14 samples per revision/cell and exceeded 10% for cold startup (+12.3%), warm check (+37.9%) and cold package (+12.8%). The matching plain Release run reduced warm check and cold package to +2.5% and +4.7%. Those initial signals were sensitive to the repeat conditions. Warm startup and cold check crossed the threshold in the matching run with overlapping distributions and batch medians that reversed direction once each. Cold startup moved in the same direction in all three matching batches and shifted by 2.94 ms in aggregate. The candidate executable grew from 4.15 MB to 5.32 MB. Launch/loader and fixture noise remain possible, and the data does not attribute the startup or check changes to image size. Warm preflight increased in all three matching batches (+42.4%, +12.4% and +41.7%). The 0.6.0 source only required that the report exist and the log name a positive count. The candidate performs the authorized QA-01 report and log validation in addition to other readiness and execution work. The aggregate run does not attribute the 80.25 ms delta to any one phase.

A separate Windows no-change build comparison used three subsequent `/t:Build` samples per revision, with /m:8 and normal logging. The baseline wall median was 2.124 s and parent peak working set 109.90 MiB. The candidate medians were 6.639 s (**+212.6%**) and 131.05 MiB (**+19.2%**). Each baseline issued zero compiler, librarian or linker invocations. Each candidate issued zero compiler, 20 librarian and 22 linker invocations. The diagnostic build confirmed `MinimalRebuildFromTracking=False` on the static librarian, with linker input tracking reporting newly written archives newer than their consumers. This setting dates to ENG-03 and protects against stale members after source removal. No-change work has increased since ENG-04's initial 0.6.1 observation. Clean-build durations were collected for provenance in different run conditions and are excluded from this comparison. [Static librarian configuration](../build/native-visual-studio.props) · [ENG-04 native build baseline](milestone-7-eng04-characterization.md#native-solution-build)

The v145 probe called the candidate's real `read_smoke_evidence(0, path)` 501 times on the same completed one-case report and asserted the returned evidence on every call. Median was 0.081 ms and p95 0.264 ms. This warm in-process measurement makes repeated report parsing alone an unlikely explanation for the preflight delta in these fixtures. It leaves launch, observations, child work and inter-step overhead to isolate. CPP-13 source is unchanged by the probe.


Reproduce in the reusable checkout with the same v145 Developer PowerShell and ENG-04 Python dependencies. Use a fresh ignored archive/output path for each repeat. Give each performance batch its own scratch output.

```powershell
$reference = (New-Item -ItemType Directory -Force out/cpp14/reference).FullName
git archive --format=tar -o out/cpp14/reference.tar f856ba0047257afb7e8623ed16eb489c7c8b69cb
tar -xf out/cpp14/reference.tar -C $reference
$candidate = (New-Item -ItemType Directory -Force out/cpp14/perf-candidate).FullName
msbuild "$reference/DarkHephy.sln" /t:Build /m:8 /nr:false /p:Configuration=Release /p:Platform=x64
msbuild DarkHephy.sln /t:Build /m:8 /nr:false /p:Configuration=Release /p:Platform=x64 "/p:OutDir=$candidate/"
# Alternate executable order across three seven-trial pairs.
$env:DARKHEPHY_BINARY = "$reference/out/windows-x64/Release/darkhephy.exe"
$env:DARKHEPHY_PERFORMANCE_OUT = (Join-Path (Resolve-Path out/cpp14).Path 'paired-reference-1.jsonl')
py -m pytest python/tests/characterization/test_characterization_performance.py
# Use $candidate/darkhephy.exe and a fresh JSONL for the other revision and each later batch.
# For no-change comparison, time three alternating Build invocations with the same per-revision options.
# Save MSBuild normal logs and parent peak working set. Use /flp:verbosity=diagnostic once to trace relinks.
```

1. Engineering and QA owners profile controllable startup, ready environment observation, Editor launches and per-step overhead on the same fixture. Separate process launch from parser/workflow and native child time. Repeat with fixed machine load and alternating order, retaining command and stage timings. Cover cold/warm startup and check, warm preflight and the earlier warm-check/cold-package signals. Keep QA-01 evidence acceptance and verify the same behavior corpus after any performance change.
2. Build owner gates static archive recreation on real member/content changes while keeping stale-member protection. Use compiler and librarian traces before and after, and retain removal/rename, incremental and concurrent include/build fixtures. Confirm an unchanged second build issues zero librarian and linker work, then rerun parity.
3. Close after three or more matched batches for both revisions show the affected medians within 10% or the Release maintainer records the measured impact, cause and an explicit disposition per residual cell. For the no-change build, measure at least three samples, verify the zero-command invariant after the fix or secure an explicit Build/Release disposition, and preserve the stale-member rejection. The [recorded CI disposition](#ci-build-cost-disposition-and-remaining-cpp-14-gates) satisfies the latter path for the measured residuals.


## Release boundary and follow-ups

DIST-02 owns the release-candidate SHA and fresh release-host qualification. It also owns real Harbor Unreal preflight and completed Smoke, Launcher and pinned-source strict packages with Pak/IoStore and content/boot evidence, production Perforce and UGS, SMB and HTTP delivery and independent readback, elevated installation and restart, and large ZIP64 payload qualification. Those cases were outside the controlled local runs. The required Phase F issues above stay with their Phase F owners. [DIST-02 scorecard](milestone-7-engineering.md#phase-g--qualification-and-release) · [0.6.0 live baseline](milestone-6-acceptance.md#acceptance-matrix)

Remaining CPP-14 closure work

1. Record Engineering, QA and domain-owner dispositions on the corrected tree (F14-4).
2. Retain a successful required hosted matrix for the final candidate (F14-5).

The corrected candidate verification above takes precedence over the original 0.6.33 findings. The project has recorded [its acceptance of the residual CI build cost](#ci-build-cost-disposition-and-remaining-cpp-14-gates). Phase F remains open until the two remaining gates close.
