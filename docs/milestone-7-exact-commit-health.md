# M7-QUAL-02 exact-commit hosted health

**F14-5 remains OPEN / BLOCKED.** On the selected Dark Hephy 0.6.37 candidate, Linux, quality and release-version succeeded. GitHub cancelled macOS before assigning a runner. The Windows job had passed the MSVC build with code analysis, MSTest, the incremental archive check and Natvis schema validation. Windows parity and CLI contracts were still incomplete at the 2026-12-31 17:48 UTC evidence snapshot. Build and Release own closure. [Acceptance scorecard](milestone-7-engineering.md#acceptance-scorecard) · [F14-5 criteria](milestone-7-cpp14-phase-f-audit.md#f14-5--required-evidence--hosted-merged-sha-matrix-incomplete) · [DIST-02 ordered closure](https://github.com/ocarizr/dark-hephy/blob/1ab7145fb0d40d136afaedbf4d3bdb4ca7597625/docs/milestone-7-dist02-acceptance.md#ordered-closure-work)

## Candidate and run selection

| Exact main revision and tree | Hosted main push | Disposition |
| --- | --- | --- |
| 0.6.37 `aaecd8f7a9eb4015973c722de0ca458fc20907d2`, tree `67382ffa0b035bd3babab755490c250a947dce37` | [53005560748, attempt 1](https://github.com/ocarizr/dark-hephy/actions/runs/53005560748/attempts/1), started 2026-12-31 17:08:30 UTC | **Selected product candidate and downstream handoff.** The [Task 01 review](milestone-7-phase-f-owner-review.md#candidate-and-scope) identifies this commit. After the original DIST-02 snapshot, [#117](https://github.com/ocarizr/dark-hephy/pull/117) preserved the CLI restart exit on a report flush fault, [#118](https://github.com/ocarizr/dark-hephy/pull/118) added the pre-submit cancellation checkpoint, and [#119](https://github.com/ocarizr/dark-hephy/pull/119) shared UGS resume receipt and pin validation. The changes include their tests and patch release metadata. |
| 0.6.37 `ac0ba7c28e052d5a621f05fe876ec4a63141a809`, tree `fab5c448dce336fbca7bf5eed3f9401ac0daea18` | [53008517451, attempt 1](https://github.com/ocarizr/dark-hephy/actions/runs/53008517451/attempts/1), started 2026-12-31 17:28:38 UTC | Source for the Task 02 branch and a separate hosted run. [#116](https://github.com/ocarizr/dark-hephy/pull/116) adds only the Task 01 owner review and advisory inventory. The different commit and tree have their own Windows, Linux, macOS, quality and release-version evidence. At 17:48 UTC its Linux, quality and release-version jobs passed, with Windows and macOS still running. Its Linux parity and executable archives had separate IDs (18347038794 and 18346489715). |
| 0.6.34 `c9a5eaaadbb5dc5bbc10a9d86cfc448052b9c5f9`, tree `98419fc3acec14c84c4fe9004b423f6ceded8abf` | [52356984687, attempt 1](https://github.com/ocarizr/dark-hephy/actions/runs/52356984687/attempts/1), 2026-12-28 | Historical DIST-02 snapshot now completed with failure. Windows, Linux, quality and release-version passed, [macOS was cancelled](https://github.com/ocarizr/dark-hephy/actions/runs/52356984687/job/161938893435), and publish was skipped. Its five observed artifacts and any same-tree PR evidence belong to the earlier audit. |

Only run 53005560748 supplies hosted evidence in the candidate gate table. Its metadata identifies `push`, `main`, attempt 1 and the selected SHA. The completed Linux, quality and release-version logs print that exact SHA from `git log -1 --format=%H` after checkout. The tree above was resolved from the Git object. For Windows, the run and TRX upload identify the candidate and attempt, and the checkout step succeeded. The downloadable job log was unavailable at the snapshot, so its printed checkout SHA and tool versions remain pending. The macOS job has no checkout.

## Observed gates

| Candidate lane | Result and scope |
| --- | --- |
| [Linux native · 164122242464](https://github.com/ocarizr/dark-hephy/actions/runs/53005560748/job/164122242464) | Passed on Ubuntu 22.04 image `20261213.390.1`, .NET SDK `8.0.428`, Python `3.12.16`, pytest `9.2.0`. The uploaded ELF identifies Ubuntu Clang `14.0.0-1ubuntu1.1`. Release and Debug each reconciled 27 targets, 121 sources, 63 edges, 20 archives and 75 standalone public headers. The downloaded Release inventory matches the committed projection row for row, including 111 headers across all visibility classes. The verified compiler commands and ABI probe cover RTTI disabled and exceptions enabled. Release CLI pytest collected 924, with 781 passed and 143 skipped. The CLI entry suite ran the executable's checked-in-version assertion. |
| [Windows native · 164122242483](https://github.com/ocarizr/dark-hephy/actions/runs/53005560748/job/164122242483) | The `windows-2025-vs2026` job passed the Release MSVC v145 build with code analysis, native VSTest, incremental archive check and installed Natvis XSD validation. The TRX confirms 303 results across all 21 DLLs in the candidate Windows inventory, 287 passed, 16 intentional skips, zero remaining failed or blocked. Exact Visual Studio, MSVC, VSTest and Python versions, `/GR- /EHsc` compiler and exception probes, Release/Debug/ASan parity, Windows project Natvis registration, Windows pytest outcomes and the executable ZIP were still pending verification. The MSVC code analysis step passed independently of parity. |
| [macOS native · 164122242575](https://github.com/ocarizr/dark-hephy/actions/runs/53005560748/job/164122242575) | Cancelled at 17:23:53 UTC without a runner or steps. The check annotations say the hosted job was never acquired after multiple attempts and cite macOS arm64 capacity constraints. Both authenticated job-log paths returned 404. No exact-candidate host versions, Release/Debug/ASan parity, RTTI-disabled source gate, linked exception ABI check, CLI results or executable were produced. Darwin's linked build uses RTTI with exceptions and a separate RTTI-disabled source/header check. [CPP-07 policy](cpp-07-production-rtti.md) |
| [Quality · 164122295150](https://github.com/ocarizr/dark-hephy/actions/runs/53005560748/job/164122295150) | Passed on Ubuntu 24.04 image `20261129.29.1`, .NET SDK `8.0.428`, Python `3.12.16`, pytest `9.2.0`; installed `clang-tidy-18` package `1:18.1.3-1ubuntu1`. Engineering tests collected 172, with 162 passed and 10 skipped. Release policy scanned 559 files, with 1,144 advisories and zero legacy identities, exception records or blocking findings. Formatting, clang-tidy, Linux Debug ASan build and parity passed. ASan parity also verified compiler and clang-tidy command coverage. Pytest against the ASan binary collected 924, with 781 passed and 143 skipped. The job did not retain an ASan or analysis parity JSON or print the selected `clang++` package version. |
| [Release version · 164122241958](https://github.com/ocarizr/dark-hephy/actions/runs/53005560748/job/164122241958) | Passed on Ubuntu 24.04 image `20261129.29.1`. The log identifies the checkout and push `before` as `ecee50cb6a98259024fe6764520b6ea9c2b6f1c6`. The committed classifier reproduced `0.6.37` against that parent and the committed changelog check passed. The original hosted step writes the result to its output without printing the version. This is the version and changelog check. The separate publish job had no result at the snapshot. [Release workflow](../.github/workflows/release.yml) |

### Intentional skips

The raw VSTest TRX reports 287 passed and 16 failed. The qualification runner converts only results whose native assertion starts with its explicit skip marker. All 16 raw failures had that marker and matched the normalized `NotExecuted` results by test ID. The retained normalized TRX reports 303 total, 287 executed and passed, 16 not executed, and zero failed, error or timeout results. [Native qualification runner](../python/tests/build_checks/run_native_tests.py)

| Native skip scope | Count | Condition from the original result |
| --- | ---: | --- |
| Worker authority and installer | 5 | Actual-token denial and four installer cases require a standard Windows token. |
| Managed authority and restart | 2 | Disposable elevated host with the protected managed test fixture. |
| Perforce and UGS | 2 | Approved dedicated Perforce publication and UGS source qualification inputs. |
| ZIP64 boundaries | 2 | Opt-in output paths for the 65,535-entry and 4 GiB cases. |
| HTTP, SMB and Launcher inventory | 3 | Explicit HTTP endpoint, SMB definition and seven-Launcher-install inventory. |
| Archive interruption and directory publication child workers | 2 | Entrypoints invoked through their owning Python qualification tests. |

The candidate's Linux Release and Linux ASan pytest progress agree by test directory. Each has 58 skips in Unreal qualification, 27 CLI, 22 provisioning, 18 artifacts, 11 characterization, five build checks and two artifact qualification. The quality preflight's ten skips are all in build checks. The checked-in test guards include host-specific Windows and MSVC coverage, tests requiring a native binary in the quality preflight selection, and opt-in Unreal, installed-tool, external publication and performance fixtures. Those guards explain why such skips exist. The original invocation omitted `-rs` and JUnit export, so its exact reasons and totals by reason cannot be recovered from the raw output. This limits the observed pytest evidence. [Qualification dispatch](../python/tests/qualification_support/qualification_prerequisites.py) · [Hosted workflow at the candidate](https://github.com/ocarizr/dark-hephy/blob/aaecd8f7a9eb4015973c722de0ca458fc20907d2/.github/workflows/health.yml)

## Verified archives

For the three available candidate archives, the REST metadata names `main`, the selected SHA and run 53005560748. The Linux job printed both artifact IDs and ZIP digests in attempt 1. The Windows TRX upload succeeded in that attempt and its artifact creation time falls in the job's execution window. Artifact metadata binds the run ID. Attempt attribution also uses the attempt-specific upload step, logged IDs, job time window and exact checkout. All three downloaded ZIP hashes matched the GitHub SHA-256 digests and their members passed CRC validation.

| Artifact and contents | ZIP SHA-256 | Member SHA-256 |
| --- | --- | --- |
| [native-mstest-results · 18348276049](https://github.com/ocarizr/dark-hephy/actions/runs/53005560748/artifacts/18348276049), `native.raw.trx` and `native.trx` | `6267dfdd477f50db4b84e9d0097380748e8051683a7cf3c8a66f4d641f1ad6a9` | Raw `2ef5abbb8c3782bd5a680fdf2975d74a2ebbf986bd9af839db554c40b52f91fa`, normalized `ea2d0725330a28c827903a560a7e60fe0f0b7abaaa0f8465e8540e426146d9f7` |
| [native-parity-linux · 18346607189](https://github.com/ocarizr/dark-hephy/actions/runs/53005560748/artifacts/18346607189), `native-parity.json` | `3aceefe66684ab56ee62b1d5970740db5f9cc87eb0b1e1b4d79afda6d94b5543` | `3d6db3ff11b848ee404d1d0162db407de7cacc930f77ba78d91be3878c7ed12e` |
| [darkhephy-`aaecd8f…`-linux · 18346352800](https://github.com/ocarizr/dark-hephy/actions/runs/53005560748/artifacts/18346352800), `darkhephy`, 2,517,952 bytes, executable ELF64 x86-64 PIE | `30bc363efee7919d61e7603bf8153c776b08d8c273de9d3d342c11a29166aef1` | `f8732287d93271e3d984f874570ae2492db94551223c2316a44c87e2868c1f7c` |

The ELF contains `0.6.37`. Its path and upload step agree with the Release CLI job and the hosted version assertion. The original upload has no test-time binary digest to compare against the member. The archive was inspected as bytes. No Windows or macOS parity ZIP or executable ZIP was listed for the selected run at the snapshot.

GitHub lists expiry for the three linked archives at 2027-03-31 17:08:30 UTC. Job logs and artifacts also depend on repository retention and access. The links and sanitized results here preserve the evidence reference, checksums and findings after expiry. The source ZIPs were kept only under ignored `out/f14-5-hosted/` in the reusable checkout. Keep any authorized long-term copy of raw material in the project's protected evidence storage.

## Reproduce the inspection

With authenticated read access, collect the existing run metadata, attempt-specific jobs, annotations, jobs' logs, and artifact ZIPs into ignored scratch. The following commands use GitHub CLI syntax for the same REST endpoints. Repeat for other job or artifact IDs as required.

~~~bash
api=repos/ocarizr/dark-hephy
run=53005560748
sha=aaecd8f7a9eb4015973c722de0ca458fc20907d2
gh api "$api/actions/runs/$run"
gh api "$api/actions/runs/$run/attempts/1/jobs" --paginate
gh api "$api/actions/runs/$run/artifacts" --paginate
gh api "$api/check-runs/164122242575/annotations"
gh api "$api/actions/jobs/164122242464/logs" > linux.log
gh api "$api/actions/artifacts/18346607189/zip" > linux-parity.zip
sha256sum linux-parity.zip
unzip -t linux-parity.zip
unzip -p linux-parity.zip native-parity.json | sha256sum
git show -s --format='%H %T %P' "$sha"
python python/release/classify_version.py "$sha^" "$sha"
~~~

From the candidate source, compare the JSON with `parse_inventory`, `project` and `check_projection` in [native parity](../python/build/native_parity.py), converting inventory rows to tuples as the loader expects. Check TRX counters, the `UnitTestResult` outcomes, owning DLLs and skip markers by test ID. For each binary ZIP, compare the run/head metadata and upload job and hash its single executable member. On an authorized matching host, use `file` or a PE/Mach-O inspector and `darkhephy --version` to verify the extracted binary. The candidate's native host commands are pinned in the [workflow at the candidate SHA](https://github.com/ocarizr/dark-hephy/blob/aaecd8f7a9eb4015973c722de0ca458fc20907d2/.github/workflows/health.yml).

## Scorecard and handoff

- **Build parity, native tests, pytest, formats/headers, sanitizers and Natvis hosted evidence remain pending** under F14-5. The Windows TRX, Linux parity and CLI, both static-analysis steps and the Linux ASan scopes above are usable technical evidence. Hosted Natvis schema validation passed and still needs project registration proof. Interactive debugger disposition belongs to QA's F14-4 review.
- The health-only changes in this PR are **prospective**. They record explicit pytest skip summaries, selected compiler/SDK versions, Debug and ASan parity JSON, Linux analysis/ASan parity, and a manifest with checkout SHA/tree, run/attempt, host/architecture and tested executable version and SHA-256. The evidence uses health artifacts alongside the existing packaging inputs. This capture is absent from the selected run. Local validation covered 108 release, Natvis and parity tests with four local platform/tool skips, formatter checks, and manifest controls for successful capture, a mismatched checkout and a changed executable. The committed changes are exempt under the release classifier. The release-mode engineering scan covered 560 files and found 1,144 advisories, zero legacy identities, exceptions or blocking findings.
- Build should collect the existing Windows job when it terminates. Reconcile checkout, logged tool versions, TRX, compile mode and Natvis registration, the Release/Debug/ASan results, both pytest selections, and the candidate Windows executable and parity archive. Use the run and attempt endpoints and verify archive and executable hashes. If an expected record is absent, mark that cell incomplete.
- Build and Release should schedule a **non-publishing hosted health run pinned to `aaecd8f7a9eb4015973c722de0ca458fc20907d2`**, with the recorded parent as the classifier base, when macOS hosted capacity is available. Use an authorized health-only workflow and retain a complete single-SHA record, including per-reason pytest skips, both analyzer lanes and per-host digests. Confirm that macOS executes Release and Debug, RTTI-free source/header checks, the linked exception ABI probe, ASan and CLI, and supplies its parity and tested executable. A later candidate selection requires an explicit new SHA and fresh matrix. A different commit's artifacts cannot fill the missing cells.
- Downstream DIST-02 handoff remains **0.6.37 at `aaecd8f7a9eb4015973c722de0ca458fc20907d2`, tree `67382ffa0b035bd3babab755490c250a947dce37`, pending health sign-off**. D02-07 needs all three independently verified tested executables for this one SHA plus its baseline-host evidence. The [F14-4 human dispositions](milestone-7-phase-f-owner-review.md#human-owner-dispositions-and-dist-02-handoff) and live qualification remain separate release requirements.
