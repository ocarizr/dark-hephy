# CPP-07 production RTTI and Phase F.2 evidence

CPP-07 applies the compiler mode from the [CPP-05 handoff](cpp-05-rtti-audit.md#cpp-07-handoff) to the CLI, its production archives and repo-owned consumers of those archives. MSVC v145 x64 uses `/GR- /EHsc` and the existing static CRT selection. Linux Clang x64 uses `-fno-rtti -fexceptions`. Apple Clang arm64 uses `-frtti -fexceptions` so typed catches match exceptions raised by the system C++ library. The same compile mode applies to supported analysis and AddressSanitizer builds. Unix sanitizer link invocations retain `-fsanitize=address`.

MSTest DLLs, the platform fixture and the worker fixture share production C++ types and therefore compile in the same mode as the archives. The DLLs still link the native MSTest framework. The independent installer fixture retains its existing RTTI and sanitizer settings and crosses a process boundary. UnrealBuildTool, the native test framework and the vendor SDKs keep their own build settings. On MSVC, the existing STL configuration and typed exception metadata remain available.

## Reproduce

From a VS 2026 x64 Developer PowerShell at the repository root:

```powershell
msbuild DarkHephy.sln /m /p:Configuration=Release /p:Platform=x64 /p:RunCodeAnalysis=true
python python/build/native_parity.py --msvc-analysis --report out/native-parity.json
$suites = (Get-ChildItem out/windows-x64/Release/*_test.dll).FullName
python python/tests/build_checks/run_native_tests.py --runner (Get-Command vstest.console.exe).Source --report out/test-results/native.trx @suites
$env:DARKHEPHY_BINARY = "out/windows-x64/Release/darkhephy.exe"
python -m pytest python
```

For the Windows sanitizer run, build into a separate `OutDir` with `EnableASAN=true` and pass that directory to parity with `--sanitize --output-directory`. Use the same directory for the native suites and pytest CLI. For the disposable loopback fixtures, set `DARKHEPHY_TEST_P4_BIN` to the directory containing P4 and P4D and `DARKHEPHY_TEST_VSTEST` to the MSTest console. The limited stream client case requires a server that supports `LimitView`. The baseline and candidate discovery lists can be generated with `vstest.console.exe /ListTests` against the respective sets of DLLs.

On Linux or macOS:

```sh
mkdir -p out
dotnet msbuild build/native.proj -p:Configuration=Release '-flp:logfile=out/native-release.log;verbosity=normal'
python python/build/native_parity.py --build-log out/native-release.log --report out/native-parity.json
```

Set `MACOSX_DEPLOYMENT_TARGET=14.0` on macOS. The [required health workflow](../.github/workflows/health.yml) also checks Debug and sanitizer outputs, Linux clang-tidy inputs and CLI contracts. On macOS it runs `dotnet msbuild build/native.proj -t:CheckRttiFree -p:Configuration=Release` to check production sources with `-fno-rtti` and `-fsyntax-only`. Release parity also compiles the standalone public headers in that mode. Compare the normal-verbosity build log with parity's expected compiler and linker inputs. The Unix driver recreates objects and archives on each build. Use a separate `OutputDir` when running variants of the same host and configuration concurrently.

Parity checks real archive contents and compiler and linker inputs, and compiles each exported header in its public include view. Its isolated `dynamic_cast` and polymorphic `typeid` controls succeed with RTTI enabled and must fail in the RTTI-disabled syntax check. Another probe links the real Workflow and Execution archives and tests calls and destruction through multiple virtual ports, callback and variant values, exception unwinding and typed package and Editor evidence. The executable also catches a real filesystem exception from the standard library by both its concrete and base types. The compiler guard uses the actual language macros and features. The test suite also checks the synthetic DLL's archive read set and the production registry rejection.

## Candidate evidence

The pre-change MSVC command gate failed because the baseline CLI recipes omitted `/GR-`. On Windows x64 with MSVC 19.52.37032, the isolated Release analysis, Debug and Release ASan builds each reconciled 48 targets, 178 source entries, 20 archives and 73 standalone headers. The argument mutations and MSVC `_CL_` override failed the gate. Both Unix MSBuild projections reconciled 113 source entries in Debug and Release and retained ASan compile and link options. A projected MSBuild property change to `-frtti` failed the gate. Clang syntax controls ran with the Windows-targeting compiler.

Baseline and candidate MSTest each discovered the same 257 cases across 20 DLLs. Debug, Release and ASan each returned 246 passes and 11 opt-in skips. The parallel Release analysis rebuild compiled just the edited Workflow test. A repeat reused the compiled objects. Windows pytest 9.2.0 returned 790 passes and 75 opt-in or host-specific skips in its normal configuration. The 0.6.26 baseline satisfied the same 17 characterization and engine conformance checks as the candidate. The ASan CLI conformance, characterization and build checks returned 73 passes and eight skips. MSVC archive symbol inspection found no references to the dynamic cast, polymorphic type query or cast-to-void helpers across the 20 archives and confirmed exception runtime references. Compiler and runtime gates supply the primary evidence. The disposable Perforce fixtures exercised package identity and revalidation, archive publication and UGS replay. The older P4D could not configure the limited stream client. The same case passed with the installed P4D that supports `LimitView`.

The first hosted build with RTTI disabled on macOS aborted on missing filesystem inputs. The local archive exception probe had passed because it threw inside the executable. The Darwin exception runtime could not match typed handlers to exceptions thrown by the system library. The correction keeps RTTI enabled for all linked macOS targets, adds the system-library exception probe, and checks the macOS sources independently with RTTI disabled. [LLVM issue](https://github.com/llvm/llvm-project/issues/66117)

The prior hosted run passed Windows and Linux native health and the Linux quality job. The corrected macOS mode is subject to the same native health suite. Live Unreal packaging and Smoke, real Perforce publication, UGS application and Editor distribution, network shares, and baseline OS and release package qualification remain on the milestone scorecard for DIST-02. The CPP-07 patch version is 0.6.27.
