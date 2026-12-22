# ENG-04 Regression characterization

The reference is the released [v0.6.0](https://github.com/ocarizr/dark-hephy/tree/v0.6.0), commit `f856ba0047257afb7e8623ed16eb489c7c8b69cb`. The comparison build is 0.6.1 at `655cd15fa791d130e54345178179cd0696bab738`, the main revision containing ENG-03. Both Release x64 binaries came from source archives of those commits.

## Offline contracts

| Capture | Public evidence |
| --- | --- |
| Language and CLI | Format 1 and 2 checks, help and argument handling, text and JSON plan, built-in operation order, typed overrides and rejection, byte offsets, missing project and independent stdout, stderr and exit status |
| Windows environment | Text and JSON doctor, preparable and ready states, staged grants and denied execution, no writes during preview, ordered local staged activation, setup reuse and environment reports |
| Windows execution | Editor build, validation and Smoke order observed by the fixture child, target receipt and build report, typed Shipping package plan and argument vector, absent follow-on work after a child exits 47 |
| Publication | Offline directory binding and policy denial, no drop or scratch output, committed local directory receipt and byte readback on first publish and replay through the existing Windows MSTest fixture |

Run `python -m pytest python/tests/characterization/test_characterization.py` with `DARKHEPHY_BINARY` pointing to the host Release binary. The normal health workflow discovers the suite. The environment and execution captures use the Windows fixture contract. The directory receipt additionally requires the sibling `directory_test.dll` (or `artifacts_test.dll` on historical builds) and Visual Studio Test Platform. The common captures run on each host. No credentials, external service, real engine, worker installation or network-backed artifact store is required.

The JSON captures preserve fields, nested values, optional field presence, and array order. Text checks preserve diagnostics, line breaks and stream assignment. Literal fixture writes use explicit CRLF to match the recorded source bytes on every host. Subprocess universal newline handling accounts for line endings in CLI output. Normalization replaces only the temporary fixture root, including its escaped spelling in quoted output, and its adjacent path separator. Child arguments and all remaining path characters are preserved. For the common JSON plan the native host value is asserted before substitution. The standalone version line has a separate format check before its value is substituted, and the existing `test_binary_reports_checked_in_version` checks the candidate's exact declared version. No receipt hashes, outcomes, byte offsets or exit statuses are elided.

The [Milestone 6 acceptance matrix](milestone-6-acceptance.md#acceptance-matrix) retains the live outcomes and exact fixture boundaries for provisioning, strict Pak and IoStore, content gates, SMB, HTTP, Perforce and UGS. Protected operator receipts remain with the original records. The local directory receipt uses a 27-byte fixture and establishes committed bytes, identity and immutable replay locally. The ordinary fixture package exercises the package outcome and BuildCookRun contract. Real strict verification, installer launch, restart, and remote readbacks rely on the historical qualification and the existing opt-in suites.

### Refresh procedure

1. Verify the remote `v0.6.0` ref and product version. From the reusable checkout, archive the exact commit into an ignored directory without switching branches. Repeat with the candidate commit into a different directory.

   ```powershell
   git ls-remote origin refs/tags/v0.6.0
   New-Item -ItemType Directory -Force out/eng04/baseline | Out-Null
   git archive -o out/eng04/baseline.tar f856ba0047257afb7e8623ed16eb489c7c8b69cb
   tar -xf out/eng04/baseline.tar -C out/eng04/baseline
   ```

2. In each extracted directory build `DarkHephy.sln` with Visual Studio 18, MSVC v145, `/p:Configuration=Release /p:Platform=x64`. Keep the revision, toolchain version, `--version` output and locally calculated `Get-FileHash` with the run.
3. With the **reference** binary selected, set `DARKHEPHY_CHARACTERIZATION_RECORD` to an existing ignored directory and run the characterization suite from the working branch. Recording verifies `darkhephy 0.6.0`. Review the captured diff and fixture scope before copying the JSON files into [the expectations directory](../python/tests/characterization/).
4. Clear the recording variable. Run the same tests with the reference and with the candidate independently. Retain failed observations for review when there is an intentional future delta.

For the sensitivity check, an ignored copy of the comparison executable had its single literal `Definition valid` changed to the equal-length `Definition wrong`. The language test rejected it at the `format one` observation. The measured binaries were kept intact.

### Legacy behavior tracked for authorized changes

| Future task | 0.6.0 evidence and scope |
| --- | --- |
| QA-01 Smoke | The controlled editor returns success, reports one test in its log and creates an empty `index.json`. 0.6.0 accepts the preflight. The unchanged 0.6.0 capture records that success. The explicit QA-01 delta replays the same empty report and verifies exit 3 with an invalid evidence diagnostic on the candidate. The remaining execution observations use a schema-shaped passing report to compare the successful preflight and downstream behavior. |
| ENG-05 Qualification reporting | Existing live pytest qualifications call `pytest.skip` for unset prerequisites or opt-ins. The Milestone 6 acceptance matrix records completed qualification separately. ENG-05 will distinguish requested but blocked from optional and unrequested and retain the reason. |
| ADP-03 Git cleanliness | The 0.6.0 contract uses Git evidence for source identity. There is no common clean, dirty or unknown Git status across doctor, plan and receipts. The offline fixture's complete plan shapes retain the field absence. ADP-03 owns checking clean, dirty and unknown across those public seams. |

## DIST-02 performance reference

Measured on one Windows 11 Pro x64 host, build 26300, Intel Core Ultra 7 265KF, 20 logical processors, about 64 GiB installed RAM. Toolchain was MSBuild 18.11.1.51303, MSVC v145 14.51.36231, CPython 3.12.14, pytest 9.2.0 and Git for Windows 2.55.0.5. The final local binary SHA-256 values identify these particular builds.

| Build | SHA-256 |
| --- | --- |
| 0.6.0 | `1fd65113c71b71b9d1538b5ce1680eba33a783cc7b7260bb619fc74293d677a4` |
| 0.6.1 | `271721f2d59aade92264945e82c99989e0c455f8b0072768e3d440991cf84e59` |

### CLI

Each median uses seven trials per revision and condition. Startup uses `--version`, check uses `check`, planning uses `plan qa --json`, preflight uses `run preflight`, and package uses `run qa` with the exact Shipping Game target Marina. The harness uses the same Harbor project and stand-in child programs as the characterization. The preflight runs three controlled children with order checks. The package runs a controlled UAT substitute that writes a small stage, archive and target receipt. Wall time includes those children. Memory is the sampled CLI process peak working set from Windows process counters. It excludes children.

Cold CLI samples are first invocations of that command in a fresh trial fixture. Warm ones repeat the command in the same trial with a fresh output directory and reusable fixture products. Both launch new CLI processes. OS caches remained under normal host control and the host stayed up. Package follows the preflight in both revisions, then reuses the package fixture state on the warm run. The run does not measure live UE startup, compilation, cook, or shared storage. Compare those against the live Harbor scenarios from [Milestone 6](milestone-6-acceptance.md#candidate-checks-and-release-verdict) at DIST-02.

| Command | Condition | 0.6.0 ms | 0.6.1 ms | Wall change | 0.6.0 MiB | 0.6.1 MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Startup | Cold | 14.04 | 14.89 | +6.1% | 8.44 | 8.43 |
| Startup | Warm | 13.90 | 15.13 | +8.9% | 8.44 | 8.43 |
| Check | Cold | 14.07 | 15.63 | +11.1% | 8.84 | 8.84 |
| Check | Warm | 14.05 | 13.79 | -1.9% | 8.84 | 8.83 |
| Plan | Cold | 16.53 | 16.73 | +1.2% | 9.27 | 9.25 |
| Plan | Warm | 14.99 | 14.60 | -2.6% | 9.27 | 9.26 |
| Preflight | Cold | 253.59 | 240.30 | -5.2% | 9.70 | 9.65 |
| Preflight | Warm | 175.14 | 175.09 | <0.1% faster | 9.68 | 9.65 |
| Package | Cold | 112.77 | 115.42 | +2.3% | 9.88 | 9.83 |
| Package | Warm | 109.75 | 115.68 | +5.4% | 9.89 | 9.84 |

To repeat, set `DARKHEPHY_BINARY` and a new absolute `DARKHEPHY_PERFORMANCE_OUT` in ignored scratch. Run `python -m pytest python/tests/characterization/test_characterization_performance.py` from the current checkout with each archived binary selected in turn, using the same environment and toolchain. The runner appends raw rows and is skipped in regular pytest runs.

### Native solution build

In each archive run `msbuild DarkHephy.sln /t:Rebuild /m /nr:false /p:Configuration=Release /p:Platform=x64 /v:minimal`. Immediately repeat with `/t:Build` and no source edits. The incremental row measures the first build after a clean rebuild with no source edits. Repeat the pair three times, alternating revisions. Use a wall clock around the MSBuild process and sample the MSBuild parent peak working set at 50 ms intervals. Parallel compiler and MSBuild worker memory is outside the reported figure.

| Build condition | 0.6.0 seconds | 0.6.1 seconds | Wall change | 0.6.0 MiB | 0.6.1 MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| Clean rebuild | 45.57 | 47.31 | +3.8% | 83.40 | 87.05 |
| Incremental, no source edits | 1.35 | 1.83 | +35.7% | 82.12 | 86.05 |

The [sanitized raw measurement rows](milestone-7-eng04-performance.csv) retain durations and bytes for DIST-02. Local binaries, test logs, and build outputs are under ignored `out/eng04`.

The cold check delta is about 1.6 ms. The warm direction reverses and the cold sample ranges overlap. Launch and 1 ms polling granularity make the single cold median inconclusive. The incremental build delta is about 0.48 s and all three candidate samples exceed all three reference samples. Each 0.6.1 incremental log records eight librarian invocations and ten linker invocations, with no compiler invocations. The 0.6.0 logs record zero for all three. MSBuild reports that the regenerated libraries are newer than their consuming binaries. The trigger for repeated library generation remains open for build-owner review. Both observations are for maintainer review at DIST-02. Timing stays opt-in and informational.
