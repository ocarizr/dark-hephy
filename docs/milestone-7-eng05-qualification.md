# ENG-05 test organization and qualification

## Run qualification

Run the ordinary Windows Release MSTest suites through the Python runner from the checkout root.

```powershell
$suites = (Get-ChildItem out/windows-x64/Release/*_test.dll).FullName
python python/tests/build_checks/run_native_tests.py --runner (Get-Command vstest.console.exe).Source --report out/test-results/native.trx @suites
python -m pytest python -rs --junitxml=out/test-results/pytest.xml
```

Native VSTest writes the raw TRX and log alongside the qualification report. The v145 C++ framework has no runtime skip assertion. The runner recognizes an exact native assertion marker reserved for an unrequested case and records it as `NotExecuted` with its reason. Direct VSTest invocation retains the raw assertion outcome. The worker filters use the actual names of their requested cases. Missing prerequisites for requested cases stay failed with a `Blocked:` reason and a nonzero exit. The report preserves runner errors and executed assertion failures. Pytest reports unrequested cases as skipped and requested cases with unavailable prerequisites as failures with a `Blocked:` reason. Ordinary platform-specific contracts retain their platform guards.

| Qualification | Request and prerequisites |
| --- | --- |
| ZIP64 | `DARKHEPHY_QUALIFY_ZIP64` requests both size and entry-count cases. The pytest cases need `DARKHEPHY_QUALIFY_VSTEST` and the Release artifact DLL and create their own output paths. A direct native run can request an individual case through its existing `DARKHEPHY_TEST_ZIP64_SIZE_OUTPUT` or `DARKHEPHY_TEST_ZIP64_COUNT_OUTPUT` path. |
| Directory worker | The local case accepts `DARKHEPHY_QUALIFY_DIRECTORY` or the existing combination of VSTest and a qualification output root. The mounted case uses `DARKHEPHY_QA_TEST_SHARE`. Both need a Release binary, `directory_test.dll`, VSTest and a scratch root. The parent passes the native stage, control and store roots to the worker. |
| Launcher and source Unreal | The existing case-specific engine variables opt in to their respective pytest cases. The mounted Launcher case also needs its specific engine. For the native target discovery matrix, set `DARKHEPHY_QUALIFY_TARGETS_ROOT` or use `DARKHEPHY_QUALIFY_TARGETS` to explicitly request it and check that the root and installations are available. |
| Installer fixtures | Standard-worker fixtures run where the current Windows token supports them. `DARKHEPHY_QUALIFY_INSTALLER` makes failure to meet the standard-worker prerequisite an explicit block. For the elevated native fixtures, set the existing `DARKHEPHY_MANAGED_TEST_FIXTURE` on a disposable worker or use `DARKHEPHY_QUALIFY_MANAGED_INSTALLER` to request the qualification with independent prerequisite reporting. |
| Perforce and UGS | Keep the existing vendor fixture and receipt paths. When selected, the test expects the required vendor files, native runner or receipt and evaluates their content with the existing assertions. |

## Discovery reconciliation

Use pytest `--collect-only -q` from `python/` and VSTest `/ListTests` against the eight Release test DLLs. Compare pytest case names including the complete parameter ID and native method names from discovery. Each existing name resolves to one test. Filename and MSTest class moves are listed in the [discovery index](milestone-7-eng05-discovery.csv). The 704 baseline pytest cases and 174 baseline native cases are retained. Discovery after the split reports 709 pytest and 177 native cases.

- The former `PublishesArchiveToDirectory` retains the copy, path alias, replay and Python receipt readback path. `ArchiveMoveRecoversWithoutRegressingLatestAndRejectsCorruption` exercises interrupted move, recovery, replay and tamper checks. `ArchivePublishersContendAndConvergeWithoutLatest` covers independent publisher contention with latest disabled.
- The existing managed authority case exercises the actual token denial as a standard worker. `ManagedAuthorityInstallsOnlyWithAProtectedFixture` exercises the formerly conditional elevated branch as an independently reported qualification.
- The managed source CLI case separates plan, doctor, reuse and layout checks into `test_managed_source_install_policy_plan_and_reuse`. The original case retains execution authority, policy rejection, satisfied environment and revision checks.
- Four reporting regressions cover unrequested, blocked, executed failure and runner-aborted native reports. Existing pytest parameter IDs are preserved.

## Scope of validation

Live Unreal builds, ZIP64 payload creation, mounted shares, Perforce infrastructure and elevated installer runs require their respective qualification environments. The local reporting checks exercise the prerequisite boundaries and small controlled fixtures. ENG-04 characterization continues to read the same reviewed 0.6.0 snapshots.

## Windows validation

| Evidence | Baseline and candidate |
| --- | --- |
| Windows Release C++ MSTest | Baseline VSTest reported 174 passes, including optional early returns. The candidate qualification TRX recorded 166 passed and 11 skipped of 177 discovered cases. |
| Python 3.12.14 and pytest 9.2.0 | 704 cases collected at baseline. The candidate collected 709 and the Windows suite recorded 636 passed and 73 skipped. |
| ENG-04 characterization | All five cases passed before and after the extraction. The reviewed captures and performance CSV retain their original contents. |
| Optional reporting repro | ZIP64 without its output or runner was falsely green at baseline. The native explicit requests for ZIP64, the directory worker, Launcher targets and the managed fixture produced four blocked results and exit 1. The corresponding pytest probes for unavailable ZIP64, directory worker and Launcher inputs produced three blocked failures and exit 1. The independent small ZIP reader, receipt readback, archive interruption recovery and local directory worker produced four passing pytest results. |
| ENG-02 and ENG-03 | The engineering register decreased from 460 to 417 identities with zero blocking findings. The Windows evaluated inventory, archive and header parity check passed. Linux and macOS were not built locally for this change. |

The test inventory is release-classified. Version 0.6.2 records the test and qualification changes before the 0.7.0 milestone release.
