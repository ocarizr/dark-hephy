# M7-QUAL-04 real Unreal performance

**D02-02 remains open.** The operator confirmed that the required historical ENG-04 Windows 0.6.0 executable is no longer retained. This record separates live diagnostic evidence from the outstanding comparison against the exact reference. Release and Unreal own disposition. [Ordered DIST-02 closure work](https://github.com/ocarizr/dark-hephy/blob/1ab7145fb0d40d136afaedbf4d3bdb4ca7597625/docs/milestone-7-dist02-acceptance.md#ordered-closure-work)

## Inputs

| Role | Build identity | Executable SHA-256 |
| --- | --- | --- |
| Required ENG-04 reference | Local Windows Release build of 0.6.0, tag `f856ba0047257afb7e8623ed16eb489c7c8b69cb` | `1fd65113c71b71b9d1538b5ce1680eba33a783cc7b7260bb619fc74293d677a4` (expected) |
| Diagnostic reference | Published Windows x64 0.6.0 release | `080d64b0da898dac01e71ce55774b4ccc28e83d86c8798aa7ab467ea20884456` |
| Candidate | Task 03 Windows Release copy of 0.6.37 at `aaecd8f7a9eb4015973c722de0ca458fc20907d2`, tree `67382ffa0b035bd3babab755490c250a947dce37` | `edf858ea14385231fc305aa0177510ee993a5721023536f26383d79054f43efd` |

Both measured executables reported the expected version. The published reference ZIP independently matched the release asset's SHA-256 `643962018f4280bcd9350cb4c9e875d3e2312bdf19e7a5c08447fac9053ab713`. The older DIST-02 audit also identifies its retained v145 reference separately with SHA-256 `c1c7962f847b2f3439c0d7ca8a3f3427b166be31ca611c765dbe2142b1570c07`. Release needs to explicitly authorize a replacement reference before applying any comparison to the release gate. [ENG-04 binary provenance](milestone-7-eng04-characterization.md#dist-02-performance-reference) · [Published v0.6.0](https://github.com/ocarizr/dark-hephy/releases/tag/v0.6.0)

The series used one Windows 11 Pro x64 build 26300 host with an Intel Core Ultra 7 265KF, 20 logical processors and 63.7 GiB of visible RAM with the existing Launcher 5.9.0 CL 61469031 installation and Editor BuildId `61469031`. UBT selected MSVC 14.50.35741 from 14.50.35717 and SDK 10.0.26100.0. The Launcher used its bundled .NET 10.0 x64. All 13 installed fingerprints in Task 03's private Launcher `engine.json` matched, including Build.version, UBT, UAT, UnrealEditor-Cmd, UnrealPak and DataValidation. The retained candidate Git archive matched SHA-256 `5c9c6b89ffa0ace218c580ab1e7c6ab7456e70341c30a02067f241578740ba5b`. HarborGame fixture tree `ab0d2b9306ac651f12305021088d503f0065a72e` and map generator blob `8aaf96395b79843935efbf9e1ca76d66d4e76917` identify the origin. The copied descriptor, configuration baseline, sources, four generated assets and the preflight definition matched the Task 03 input checksums. [Task 03 fingerprints and fixture](milestone-7-real-unreal-qualification.md#engine-and-prepared-project-fingerprints)

## Procedure

Run serially on the same worker. Give both sides the same absolute Harbor project path, unchanged input bytes per phase, engine, toolchain and strict Pak policy. Use a fresh disposable working project for each binary in each pair. Alternate which binary starts each pair. Record the three-second host CPU observation before each invocation and reject overlapping unrelated build processes. Leave the Windows filesystem cache under normal host control.

- Start each cold sequence with no project-local Editor binaries, intermediates, cook outputs or writable DDC records. Run preflight before packaging. For warm preflight, keep the Editor products and the writable DDC produced during the cold sequence and confirm a no-change Editor build. For warm packaging, reuse that DDC, create a fresh isolated package project through the package command, and verify actual Game compile, cook, staging, Pak production, inventory and boot again. The cold package can read records created by the cold preflight. Both package runs have a fresh staging tree and execute a full cook. The Launcher-supplied read-only DDC Pak is present throughout.
- Before each measured command set fresh `EditorLayoutINI` and `EditorPerProjectUserSettingsINI`. Use the following inherited cache graph so the generated EngineStartup diagnostic project also uses the same task-local writable cache. `-DDC-NoDefaultGraph` prevents fallback. Keep the source map default as Requested in preflight. Set it to Second for strict package and enable the project IoStore option to exercise the explicit Pak override. Select Requested for cook and boot, with editor content excluded by the generated package command.
- Keep one `Build.dh` from Task 03 for preflight and one minimal `Strict.dh` for package verification, boot and ZIP. Install the reference and candidate binaries beside the task evidence, then pass the same arguments to each. Keep report/output and layout paths fresh and equal-length. Use absolute paths and run the commands from the definition directory.

```text
format 2
engine unreal {
  project = "p/HarborGame.uproject"
  scenes = { quay = "/Game/Maps/Requested" }
}
pipeline selected {
  package {
    target = "HarborGame" configuration = development scenes = [@quay]
    container = pak strict = true archive = zip boot = @quay
  }
}
```

```powershell
${env:UE-LocalDataCachePath} = $taskCache
$env:MSBUILDDISABLENODEREUSE = '1'
$graph = '-DDC=(EnginePak=InstalledEnginePak,Local(DeleteUnused=false,Touch=false,DeprecationWarning=false))'
${env:UE-CmdLineArgs} = "-notraceserver -DDC-NoDefaultGraph $graph -EditorLayoutINI=`"$layout`" -EditorPerProjectUserSettingsINI=`"$preferences`""
& $binary run preflight --out $freshPreflight --file Build.dh --engine $engine
# Use a fresh layout and preferences pair for the package invocation too.
& $binary run selected --out $freshPackage --file Strict.dh --engine $engine
```

The CLI performs the Editor build, Data Validation and Smoke in preflight. The timed strict path ends at verified ZIP export. It runs its Editor build and CookList probes, then Win64 Development Game BuildCookRun with `-build -cook -stage -pak -package -unattended -nop4 -target=HarborGame -map=/Game/Maps/Requested -SkipCookingEditorContent -skipiostore`. The boot starts the staged executable under NullRHI and passes no map argument. Validate report test paths against the automation log and exit marker, then compare the package IDs, dependency and first play world. Independently hash the staged files and verify every ZIP member.

The first pilot demonstrated why the cache graph must apply at the command line. A named graph configured only in Harbor's INI worked for Harbor, and the generated EngineStartup project logged a fallback to the Installed Zen graph. The pilot was stopped during packaging and excluded. The measured series verifies the task cache in validation, cook and both CookList probes.

## Sampling

CLI wall time covers launch through signaled exit using the monotonic performance counter with approximately 50 ms process polling. The process sampler uses Windows Toolhelp ancestry and `GetProcessMemoryInfo`. The CLI uses its peak working-set counter. The Unreal tree includes the CLI's observed descendants, including UAT, UBT, compiler and staged game. Tree working set and private bytes are the highest simultaneous sampled sums across descendants and exclude the CLI. Working set can count shared pages more than once. Short-lived descendants can exit between observations or by the time a memory handle is opened. The two Editor wall observations run from first to last resident process sample and exclude launcher overhead. UAT records the native UBT and cook process durations. UAT also reports stage and package wall time from its own stopwatch to hundredths of a second. Keep native counters and elapsed samples as separate measures.

## Results

Three matched pairs completed for each condition. The 24 CLI invocations exited zero. Pair order was reference → candidate, candidate → reference, then reference → candidate. The three-second prelaunch CPU readings ranged from 4.7–19.0%. No unrelated build process was observed before launch.

Cold preflights compiled the same 20 Editor actions. Warm preflights reused the Editor products and recorded zero actions. Each preflight completed 433 passing Smoke tests with matching individual log outcomes and successful Data Validation with four warnings. Every package ran the same 16 Game build actions and a full cook with zero shader compiles. Normalized native package command lines and action multisets matched in each pair. Each strict package verified the same 139 IDs, including the requested map and shared dependency. The first play world was `/Game/Maps/Requested.Requested` in all 12 packages. Each ZIP independently matched 41 staged files. The writable filesystem caches started empty in every cold sequence and ended with matching sets of 5,367 bucket and content filenames in each pair.

Deltas divide the candidate median by the reference median and subtract one. The [raw paired samples](milestone-7-real-unreal-performance-samples.csv) retain seconds, bytes, workload counts and the evidence fingerprints shared across versions.

### End-to-end and memory medians

| Command | Measure | Cold 0.6.0 → 0.6.37 | Warm 0.6.0 → 0.6.37 |
| --- | --- | --- | --- |
| Preflight | CLI wall (s) | 90.98 → 92.40 (+1.6%) | 57.02 → 58.94 (+3.4%) |
| Preflight | CLI peak working set (MiB) | 9.05 → 9.59 (+6.0%) | 9.07 → 9.70 (+6.9%) |
| Preflight | Unreal tree peak working set (MiB) | 6,437.21 → 6,372.96 (-1.0%) | 1,564.82 → 1,561.43 (-0.2%) |
| Preflight | Unreal tree peak private commit (MiB) | 9,357.98 → 9,390.69 (+0.3%) | 1,538.16 → 1,539.11 (+0.1%) |
| Package | CLI wall (s) | 173.83 → 176.48 (+1.5%) | 138.43 → 141.45 (+2.2%) |
| Package | CLI peak working set (MiB) | 42.18 → 42.18 (0.0%) | 42.27 → 42.18 (-0.2%) |
| Package | Unreal tree peak working set (MiB) | 6,357.88 → 6,319.43 (-0.6%) | 6,403.77 → 6,527.90 (+1.9%) |
| Package | Unreal tree peak private commit (MiB) | 9,405.21 → 9,342.53 (-0.7%) | 9,358.24 → 9,576.46 (+2.3%) |

### Native timings and observed Editor spans

| Command | Measure | Cold 0.6.0 → 0.6.37 | Warm 0.6.0 → 0.6.37 |
| --- | --- | --- | --- |
| Preflight | Editor UBT (s) | 34.16 → 33.86 (-0.9%) | 1.94 → 1.94 (0.0%) |
| Preflight | Data Validation Editor (s) | 3.53 → 3.48 (-1.4%) | 2.88 → 2.88 (0.0%) |
| Preflight | Data Validation commandlet (s) | 0.08 → 0.09 (+12.5%) | 0.08 → 0.08 (0.0%) |
| Preflight | Smoke Editor (s) | 51.52 → 51.25 (-0.5%) | 50.66 → 50.46 (-0.4%) |
| Preflight | Automation test duration (s) | 14.42 → 14.42 (0.0%) | 14.42 → 14.42 (0.0%) |
| Package | Game UBT (s) | 29.65 → 29.42 (-0.8%) | 29.50 → 29.36 (-0.5%) |
| Package | Cook Editor (s) | 35.40 → 35.39 (0.0%) | 6.34 → 6.85 (+8.0%) |
| Package | UAT staging (s) | 0.64 → 0.64 (0.0%) | 0.62 → 0.63 (+1.6%) |
| Package | UAT package phase (s) | 0.00 → 0.00 (—) | 0.00 → 0.00 (—) |
| Package | UnrealPak writer (s) | 0.25 → 0.26 (+4.0%) | 0.23 → 0.23 (0.0%) |
| Package | Source CookList Editor (s) | 8.10 → 8.05 (-0.6%) | 4.34 → 4.36 (+0.3%) |
| Package | EngineStartup CookList Editor (s) | 51.60 → 51.43 (-0.3%) | 49.50 → 49.49 (0.0%) |
| Package | UAT BuildCookRun (s) | 66.52 → 66.24 (-0.4%) | 37.56 → 37.48 (-0.2%) |

## Investigation and outstanding work

The earlier DIST-02 warm Launcher comparison reported +11.6% end-to-end preflight and +16.1% CLI peak working set on 0.6.34 while a source-engine build ran on the same host. Its warm strict Pak wall median grew 1.4% after the source build stopped. In this serial 0.6.37 diagnostic, warm preflight wall rose 3.4% and CLI peak working set rose 6.9%. Warm strict Pak wall rose 2.2%. All end-to-end wall and memory changes stayed within 10% in this series. The candidate, reference build identity and cache controls differ from the older comparison. The new results establish the current diagnostic behavior and leave the older wall and memory changes unattributed. [Prior live comparison](https://github.com/ocarizr/dark-hephy/blob/1ab7145fb0d40d136afaedbf4d3bdb4ca7597625/docs/milestone-7-dist02-acceptance.md#live-results) · [CPP-14 runtime scope](milestone-7-cpp14-phase-f-audit.md#ci-build-cost-disposition-and-remaining-cpp-14-gates)

- **Preflight after the Smoke Editor exits.** The median from the last observed Smoke Editor sample to the CLI success message was 0.073 → 1.074 s cold and 0.068 → 1.127 s warm. In all three candidate warm traces, `CrashReportClientEditor.exe` remained active for most of that interval and vanished near CLI success. The published reference returned while the helper was still visible in the last sample. The candidate's Windows runtime waits for the process job to empty before it returns the leader exit. The 0.6.0 Unreal launcher reads the leader's exit after waiting on its process handle. A separate three-pair controlled run replayed the captured 294,307-byte report and 566,423-byte log through both CLIs. The interval from the stub's final timestamp to CLI return moved from 31.9 to 42.6 ms. Using the same full report with a short selection log gave 9.1 → 12.6 ms. A one-test report gave 8.7 → 9.3 ms. Report and log handling add measurable work, while the live process traces and Windows launch paths account for the much larger wait. [Candidate Windows wait](../src/platform_services/private/process_windows.cpp) · [0.6.0 Unreal launch](https://github.com/ocarizr/dark-hephy/blob/f856ba0047257afb7e8623ed16eb489c7c8b69cb/src/unreal.cpp) · [Candidate Smoke evidence path](../src/unreal/private/editor_evidence.cpp)
- **Cold Data Validation.** The native commandlet median rose 0.01 s (+12.5%), one unit of log precision. The three candidate readings were 0.09, 0.07 and 0.20 s alongside 0.08, 0.08 and 0.09 s. The full Data Validation Editor median fell from 3.53 to 3.48 s. Both versions validated five assets and exited with zero errors and the same four warnings. In the third pair, the interval from the logged start of asset validation to the success summary was 9 ms on the reference and 6 ms on the candidate. The extra native commandlet time falls outside that interval. The native log lacks finer attribution for the remaining commandlet work.
- **Individual package outliers.** In the second cold pair, the candidate's sampled private commit peak was 17.4% lower. At those peaks five reference compiler workers accounted for about 7,944 MiB and four candidate workers for about 6,355 MiB. Both runs executed the same action list. The first cold pair's UBT and UnrealPak improvements occurred inside those tools. The warm cook Editor was 13.2% faster in the first pair and 17.3% slower in the reversed second pair with equivalent cook and strict inventory work. The median warm cook delta was +8.0%. The ordinary host file cache remained in use and the traces give no repeatable version-specific cause for the individual UAT timing swings.

Release and Unreal need to choose and document an authorized replacement reference. If they choose the published 0.6.0 executable with the digest above, they can review this series against the release protocol and record their disposition of the measured differences and limits. If they choose another executable, run three new alternating pairs per condition with that exact digest and the Task 03 candidate. Resolve the attributed process-job cost and any repeatable above-threshold differences through a correction and rerun or an explicit Release disposition. The cold commandlet still needs a finer-grained capture if it repeats above threshold. D02-02 remains open pending those decisions and any required follow-up measurements.

## Evidence handoff

The private evidence is in ignored `out/m7-qual-04/`. The measured series is under `m/` with one `pNN-ref` and `pNN-can` directory per pair. Each phase has the exact CLI argument vector and relevant environment overrides in `command.json`, monotonic output marks, per-PID 50 ms memory samples, stdout and exit records, plus independent workload and digest readbacks. The `m/results/` trees include native UAT, UBT, CookList, UnrealPak, boot and Smoke logs, target receipts, inventories, ZIP exports and tool invocation and status records. The excluded pilot is under `d/`. Controlled replay samples and their fixture outputs are in `evidence-replay.json` and `replay-tmp/`. The Task 03 installation and fixture readbacks remain under `out/m7-qual-03/`.

Use the private `python/measure.py` driver on the same host with a fresh absolute work directory and the reference executable as the second positional argument. It checks the reference against the ENG-04 digest by default. The documented diagnostic used `--release-diagnostic`, which requires the published executable's distinct digest. Both modes check Task 03 provenance and select the candidate from its retained directory. Run `python/summarize.py` over the finished work directory to regenerate the sanitized CSV and phase medians. The private pytest checks cover pair validation, isolated-cache checks and the controlled Smoke report replay.

Post-run checks passed all seven private analysis tests, the controlled replay test and all 70 repository offline release tests. The first release-test pass hit a restricted-shell MSYS IPC denial in the local bare Git fixture. The 70-pass result is from the rerun in the normal Windows session. The system and work volumes had 114.3 GiB and 213.9 GiB free at the end of the series. Scoped cleanup removed 89.1 GiB of generated compiler intermediates and preserved the logs, command response files, reports, stages and ZIPs.
