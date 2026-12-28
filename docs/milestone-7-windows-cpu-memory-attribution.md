# Windows CPU and memory attribution

## Findings

The large increase is in the **MSBuild process tree during an unchanged Windows Release build**. Against 0.6.0, the current candidate used **15.86 versus 7.77 CPU-seconds**, and the build tree reached **1,579.7 versus 491.9 MiB of peak private commit**. Two sources explain the measured increase. MSBuild evaluates and tracks a larger project graph, and all eight MSBuild nodes invoke Roslyn to compile the include-map task in a fresh build session.

The earlier no-change benchmarks counted zero **C++** compiler, librarian and linker invocations. This investigation found eight C# compiler invocations per parallel candidate build. The earlier scheduling changes shortened waits while this workload still compiles the inline task on all eight nodes and checks all 50 views. The previously reported memory figure covered the parent MSBuild process only. The C# compiler processes account for the large transient peak across the build tree. The application CLI was measured separately. [Prior no-change benchmark and trace](milestone-7-cpp14-phase-f-audit.md#windows-vc-project-information-wait-trace)

The candidate uses RTTI-disabled Windows production compilation with `/GR-`. Compiler exception handling is still enabled with `/EHsc`, corresponding to `ExceptionHandling=Sync`. The prior exception work moved expected failures onto typed results while retaining exception support at boundaries. These compiler options affect the C++ program and its compilation. The extra work measured here takes place in MSBuild, the C# task compiler and Windows file tracking while C++ compilation is idle. [Windows compiler settings](../build/native-common.props#L37) · [RTTI projection](../build/native-visual-studio.props#L18)

## Where the no-change build spends CPU and memory

Eight interleaved samples per revision used `/t:Build /m:8 /nr:false /p:Configuration=Release /p:Platform=x64`, warm outputs and the same Windows x64 MSBuild 18.13.2 toolchain. The comparison used 0.6.0 at `f856ba0047257afb7e8623ed16eb489c7c8b69cb` and the PR #114 tree at `d9f7d6e7f9b4c62aefed1cc584c34e65bc3393af`. Each run used its own Windows Job Object to account for the parent and all descendants, including processes that exited before the parent. Wall time stops at parent exit. CPU time sums user-mode and kernel-mode time across processes and cores. [Windows job accounting](https://learn.microsoft.com/en-us/windows/win32/api/winnt/ns-winnt-jobobject_basic_accounting_information) · [Windows job peak memory](https://learn.microsoft.com/en-us/windows/win32/api/winnt/ns-winnt-jobobject_extended_limit_information)

| Median per build | 0.6.0 | 0.6.34 | Difference |
| --- | ---: | ---: | ---: |
| Wall time | 1.77 s | 2.70 s | +0.93 s |
| All build-tree CPU time | 7.77 CPU-s | 15.86 CPU-s | +8.09 CPU-s |
| Parent MSBuild CPU time | 2.09 CPU-s | 4.05 CPU-s | +1.95 CPU-s |
| Seven MSBuild workers combined | 5.57 CPU-s | 9.49 CPU-s | +3.92 CPU-s |
| C# compiler processes combined | 0.00 CPU-s | 2.05 CPU-s | +2.05 CPU-s |
| Exact peak private commit, build tree | 491.9 MiB | 1,579.7 MiB | +1,087.8 MiB |
| Peak working set, parent MSBuild process | 107.7 MiB | 127.3 MiB | +19.6 MiB |
| Peak private commit, parent MSBuild process | 85.8 MiB | 102.6 MiB | +16.8 MiB |

Both revisions used one parent and seven worker processes. The largest increase was in the MSBuild workers. The C# compilers and the parent each added about two CPU-seconds. C# compilation accounts for roughly **one quarter of the additional tree CPU time**. Smaller console-helper costs and independent medians explain why the rows do not sum exactly. The job's peak private commit measures committed private memory across the tree. Parent working set measures physical pages resident in one process, including both private and shareable pages. [Windows process memory counters](https://learn.microsoft.com/en-us/windows/win32/api/psapi/ns-psapi-process_memory_counters_ex)

### The transient memory peak comes from compiling the include-map task

The candidate registers `PrepareIncludeViews` with `RoslynCodeTaskFactory`. Every no-change solution build still calls `PrepareNativeIncludes` for its 50 projects. On a fresh node the task factory compiles `native-include-map.cs` before its first execution. The compiled-assembly cache is local to a process. With `/nr:false`, eight fresh MSBuild processes produced eight `csc.exe` instances in every parallel candidate sample. At `/m:1`, the candidate produced one C# compiler process and the reference produced zero. Diagnostic logs show task factory initialization followed by the Roslyn command that emits a temporary task DLL. [Task registration](../build/native-include-map.targets#L2) · [Roslyn inline task documentation](https://learn.microsoft.com/en-us/visualstudio/msbuild/msbuild-roslyncodetaskfactory) · [Task factory cache and compilation source](https://github.com/dotnet/msbuild/blob/main/src/Tasks/RoslynCodeTaskFactory/RoslynCodeTaskFactory.cs)

Each C# compiler reached about **151 MiB of peak private commit**. At the highest sampled private-commit point in the candidate tree, the simultaneous C# compiler processes accounted for a median of **1,070 MiB**, compared with **387 MiB** for the seven MSBuild workers and **80 MiB** for the parent at that point. With the same task project and one MSBuild node, the following commands separated project evaluation, first task execution and additional view work. The warm generated views already existed.

| Single-node diagnostic command | Tree CPU | Peak tree private commit | C# compilers |
| --- | ---: | ---: | ---: |
| Evaluate the project and query `NativeViewKey` | 0.55 CPU-s | 53.7 MiB | 0 |
| Run `PrepareNativeIncludes` for the CLI view | 0.95 CPU-s | 209.8 MiB | 1 |
| Run `PrepareNativeIncludes` for all views | 1.20 CPU-s | 209.8 MiB | 1 |

This control places the jump in commit at first execution of the inline task. Additional views cost CPU within the MSBuild node. On a warm build the task enumerates the generated headers, checks file attributes and compares forwarder contents against the expected mapping. It reads the existing forwarders even when it writes none. These checks enforce ownership and public-header boundaries. [Header-map verification](../build/native-include-map.cs#L257)

### The larger graph accounts for most of the MSBuild CPU increase

Windows went from **19 to 50 native projects**. The VC project-information traces recorded **15 to 41 request tasks** and **37 to 114 child requests**. The shared native inventory contains 50 targets, 208 declared source items, 128 header items and 114 project edges. Each Windows project evaluates its imports and selects its inputs. MSBuild sets up the toolset, applies compiler and linker settings, resolves references and checks tracked inputs and outputs before deciding to skip the native tools. [Shared native inventory](../build/native-inventory.props) · [Windows reference projection](../build/native-visual-studio.props) · [Project-information trace](milestone-7-cpp14-phase-f-audit.md#windows-vc-project-information-wait-trace)

Under `/m:1`, two MSBuild evaluation profiles put aggregate evaluation elapsed time at **0.73–0.74 s** in the reference and **2.14–2.16 s** in the candidate. The largest increases were properties (**0.48–0.49 to 1.01–1.04 s**), item and lazy-item evaluation (**about 0.05 to 0.51 s**) and target evaluation (**0.16–0.17 to 0.52–0.53 s**). The profile records repeated expansion of the native inventory and the Windows header-only reference projection. These are evaluation timings from single-node diagnostics. [MSBuild evaluation and execution](https://learn.microsoft.com/en-us/visualstudio/msbuild/build-process-overview)

A separate single-node logger sampled process CPU and CLR allocation totals at MSBuild event boundaries. It assigned intervals to the innermost active phase. The ranges use two runs per revision. These are diagnostic event windows, with logger overhead and without external Roslyn child CPU.

| Event window | 0.6.0 CPU ms | 0.6.34 CPU ms | 0.6.0 allocated MiB | 0.6.34 allocated MiB |
| --- | ---: | ---: | ---: | ---: |
| Project evaluation | 375–391 | 1,094–1,234 | 38.0–38.4 | 226.2 |
| Native tracking and tool-task windows | 172–234 | 859–1,016 | 23.5 | 120.3–120.5 |
| Reference and output queries | 188–219 | 453–516 | 26.8–27.0 | 77.0–77.5 |
| Include-map target, parent CPU only | 0 | 500–547 | 0 | 61.7–61.8 |
| Other target execution | 406–438 | 922–1,156 | 59.9–61.4 | 168.3–168.5 |
| Outside target events | 63–109 | 63–78 | 3.8–4.9 | 6.5–6.6 |

Allocated bytes measure managed allocation churn, including objects that are later collected. The largest rise in churn was in project evaluation. The longer VC reference-request intervals also include scheduler waiting, so their elapsed duration is separate from CPU work. [CLR allocation counter](https://learn.microsoft.com/en-us/dotnet/api/system.appdomain.monitoringtotalallocatedmemorysize)

### What grew inside the parent MSBuild process

The larger tree peak is separate from the parent increase. Four late-build snapshots per revision used Windows memory-region and working-set queries to classify resident pages in the parent. The scans accounted for 99.6–101.3% of the working set sampled around each walk. Pages can change residency during a scan.

| Parent MSBuild memory measure | 0.6.0 | 0.6.34 | Difference |
| --- | ---: | ---: | ---: |
| Private-type resident pages in late snapshot | 40.83 MiB | 51.52 MiB | +10.69 MiB |
| Resident image pages in late snapshot | 61.88 MiB | 66.63 MiB | +4.75 MiB |
| Other mapped resident pages in late snapshot | 1.12 MiB | 1.14 MiB | about +0.03 MiB |
| Parent private commit at snapshot | 83.75 MiB | 94.82 MiB | +11.07 MiB |
| Maximum reported CLR heap commit in a separate sampled run | 30.64 MiB | 38.66 MiB | +8.02 MiB |

The parent holds more private resident data and more image-backed pages. The larger managed heap and the allocation profile place much of the private increase in build work associated with evaluation, tracking, reference resolution and includes. Runtime and build-task DLL pages account for some of the image increase. CLR heap commit updates around collection, while the region walk measures resident pages at a point in time. These are separate measurements. An exact split by retained managed object type or native allocation call stack requires a symbolized heap capture. [Working-set query](https://learn.microsoft.com/en-us/windows/win32/api/psapi/nf-psapi-queryworkingsetex) · [CLR memory counters](https://learn.microsoft.com/en-us/dotnet/framework/debug-trace-profile/performance-counters#memory-performance-counters)

## What changed in the running CLI

The existing ENG-04 controlled harness ran the archived 0.6.0 and current `darkhephy.exe` in three seven-trial batches per revision. Warm preflight had the same median process-tree CPU time in both builds. Warm package used less CPU in this run. Cold preflight differed by about one accounting tick and the sample ranges overlapped. Startup, check and plan were too short for reliable CPU attribution with this process-clock resolution. [ENG-04 fixture and timing protocol](milestone-7-eng04-characterization.md#dist-02-performance-reference)

| Controlled warm CLI command | Tree CPU ms, 0.6.0 → 0.6.34 | CLI peak working set, 0.6.0 → 0.6.34 | CLI peak private commit, 0.6.0 → 0.6.34 |
| --- | ---: | ---: | ---: |
| Preflight | 172 → 172 | 8.18 → 8.66 MiB | 1.51 → 1.52 MiB |
| Package | 125 → 109 | 8.42 → 8.71 MiB | 1.61 → 1.63 MiB |

Seven separate resident-page snapshots per case identify the image behind the small increase. During warm preflight the total working set rose **8.02 to 8.39 MiB**, while pages belonging to `darkhephy.exe` rose **1.14 to 1.50 MiB**. Warm package showed **8.36 to 8.70 MiB** total and **1.41 to 1.71 MiB** from `darkhephy.exe`. Private resident data changed little at these sample points. The extra CLI residency in these fixtures is primarily pages of the executable itself.

The executable grew **3.96 to 5.08 MiB**. PE headers place **1,061 KiB** of the **1,146 KiB** on-disk increase in `.text`, with 71.5 KiB more read-only data and 13 KiB more unwind table data. The linker PDBs record about **829 KiB of net growth in attributed text contributions**. Among the new separately named archive contributions are Perforce (185 KiB), UGS (93 KiB), syntax (83 KiB), CLI (70 KiB) and Git (68 KiB). Existing archives changed too, and some code moved between archives. These by-archive figures describe linked code placement across two product revisions. Isolating an individual compiler flag would require the same sources and link graph on both sides. [Repository ownership history](architecture-ownership.md)

## Reproduction and scope

- **Build accounting.** Run both warmed solutions with the same x64 Visual Studio environment, `/m:8`, `/nr:false` and the existing output directories. Launch each build in a fresh Job Object, record job user and kernel CPU time and peak private commit, and sample the parent and descendants. Repeat with `/m:1` to check whether Roslyn compilation follows the number of nodes executing the task. All measured no-change solution builds issued zero `CL.exe`, `Lib.exe` and `link.exe` commands. The diagnostic harness adds some wall-clock overhead.
- **Evaluation and allocation.** Use `/profileEvaluation` for the evaluation passes in a single-node build. The phase logger samples the process CPU clock and CLR allocation counter at MSBuild event boundaries. Use the live CLR counters plus a memory-region walk for separate heap-commit and resident-page observations.
- **Runtime.** Use the archived 0.6.0 binary and the current fresh Release binary with the ENG-04 fixtures. SHA-256 was `c1c7962f847b2f3439c0d7ca8a3f3427b166be31ca611c765dbe2142b1570c07` for the reference and `6356153a9b8eb03c34247b277b21e360ad596e2327370e580b48f3813bacd203` for the candidate. These fixtures characterize local stand-ins and descendant CPU. Live Unreal, UAT and network delivery are separate workloads.
- **Local evidence.** Raw process counters, profile scripts, region samples, phase logs, PDB contribution summaries and fixture results are in `out/cpp14/cpu-memory-attribution/` in the reusable checkout.
