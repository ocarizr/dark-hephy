# Native development and delivery

Open [DarkHephy.sln](../DarkHephy.sln) in Visual Studio 2026 on Windows. The checked-in C++ project uses MSBuild, MSVC v145, the Windows 10/11 SDK and C++20. Install the Desktop development with C++ workload and the v145 x64 build tools. Visual Studio is the primary development and debugging environment. The [MVP walkthrough](../README.md) covers the implemented commands.

## Build the CLI and domain tests

Prepare the Debug include views before opening the solution for the first time. From a
Visual Studio Developer PowerShell at the repository root, run the following command. Use
`Release` for that configuration. Rerun the preparation after changing the native include
inventory or cleaning the configuration if you plan to open the solution before building.

```powershell
msbuild build/prepare-includes.proj /t:PrepareNativeIncludes /p:Configuration=Debug
```

Solution Explorer lists the tracked public headers. IntelliSense uses the same evaluated
target view as MSVC. When navigating through a forwarding include, follow its relative
include to edit the tracked header.

From a Visual Studio Developer PowerShell at the repository root:

```powershell
msbuild DarkHephy.sln /m /p:Configuration=Release /p:Platform=x64
.\out\windows-x64\Release\darkhephy.exe --version
```

For Linux or macOS, check out the same revision on the target host. Install a .NET SDK with MSBuild for the **build machine**, plus a native C++20 compiler and SDK. On macOS install the Xcode command-line tools and select the active SDK. Both builds link the language, workflow, Unreal and artifact store static libraries. A .NET runtime is unnecessary for running the resulting C++ binary.

```sh
dotnet msbuild build/native.proj -p:Configuration=Release
# On Linux
./out/linux/Release/darkhephy --version
# On macOS
./out/macos/Release/darkhephy --version
```

The Unix driver invokes `clang++` on its host (Apple Clang on macOS) and accepts `-p:Compiler=/path/to/clang++`. It builds one static archive per domain. Developers can drive these native jobs from Windows through a provisioned Linux or Mac builder. The Windows solution currently builds the Windows executable. No project-generation phase is required. [Microsoft C++ toolchain support](https://learn.microsoft.com/en-us/cpp/build/clang-support-msbuild) · [Apple command-line tools](https://developer.apple.com/documentation/xcode/installing-the-command-line-tools/)

## Shared MSBuild inventory

Edit [native-inventory.props](../build/native-inventory.props) when adding or moving a native
source, header, project or dependency. Each source and header has one owner. Keep the paths
relative to the build directory. The health check scans src and tests recursively for missing
and duplicate entries. Use the [Phase F conventions and CPP-02 handoff](naming-and-includes.md)
when preparing layout or include changes. Add a Visual Studio project shell and register it in the solution when
adding a Windows target. Mark exported headers with the Public metadata.

The [include edges](../build/native-include-edges.props) govern header visibility independently of
the project references that govern linkage. Use the physical header owner for each logical key.
An exported header's dependencies are marked public for transitive visibility. A contract edge
exposes the contract declarations and the headers they require. Declare a direct edge when a
source adds a direct include from another project. Use quotes relative to the private root for
private headers. The generated views live under `out/<host>/<configuration>/includes`.
MSBuild prepares them before compilation and checks existing forwarders against the evaluated
mapping. Run Clean and rebuild if the generated files were modified.

Windows uses MSVC project references and Clang uses the same direct edges to order the
archives at link time. Each compiled production target produces one static archive. The
UGS library builds on each host. The live Editor and application producers and the concrete
Perforce publisher use the Windows source set. Models and platform contracts are header-only projects. Platform services build a host static library and an offline fixture that pytest runs on Windows, Linux and macOS. The Windows
implementations and MSTest and provisioning fixtures declare their host and reason in the
inventory. Header and implementation ownership can be reviewed against the engineering matrix.

Run the following after the Release build from the same host. On Windows use the x64 VS
Developer PowerShell so the verifier can invoke MSVC and its librarian. For a Debug build add
the corresponding --configuration option. When overriding the Unix compiler, pass the same
path to --compiler.

```sh
python python/build/native_parity.py --report out/native-parity.json
python -m pytest python/tests/build_checks/test_build_parity.py python/tests/engineering_checks/test_engineering_quality.py
```

PR and main health compare the actual MSBuild evaluation with the expected inventory for each
host, inspect archive member lists and syntax-check each exported header in its own translation
unit with its public-only view and compiler system headers. Reports retain target, header, source, dependency and archive evidence from each runner.

## Development checks

Start a behavior change with a failing test in the domain that owns it. Use the CLI contract test when the behavior crosses domains. Make the smallest implementation pass, refactor, then run the native MSTest suites and the pytest CLI contracts again. The parser binds operation spellings, the workflow library resolves ordered steps against an adapter's declared capabilities, the Unreal adapter owns tool discovery, native invocations and evidence, the artifact store owns verified publication, and the Provisioning library owns preparation of operator-authorized custom dependencies. The CLI composes those libraries and passes the resolved plan to execution.

In Developer PowerShell for VS 2026:

```powershell
msbuild DarkHephy.sln /m /p:Configuration=Release /p:Platform=x64 /p:RunCodeAnalysis=true
$suites = (Get-ChildItem out/windows-x64/Release/*_test.dll).FullName
python python/tests/build_checks/run_native_tests.py --runner (Get-Command vstest.console.exe).Source --report out/test-results/native.trx @suites
python -m pip install --upgrade -r python/testing/requirements.txt
$env:DARKHEPHY_BINARY = "out/windows-x64/Release/darkhephy.exe"
python -m pytest python
```

Production and its in-process consumers compile with C++ exceptions enabled. Windows and Linux disable
RTTI. macOS retains RTTI for system C++ exceptions and runs a syntax-only check with RTTI disabled.
Native parity verifies the evaluated compile mode, actual build inputs and standalone public headers.
Use the [CPP-07 verification commands](cpp-07-production-rtti.md#reproduce) to retain compiler and linker evidence.
Run `python -m python.engineering.check_engineering --base origin/main --release` for the
[production explicit-error rules](cpp-13-explicit-errors.md). The native parity run also
checks both shared Result forms for enforced discarded-result diagnostics.

The shared MSVC settings enable level-four warnings as errors, standards-conforming preprocessing, the standard C++ version macro and STL hardening across all libraries. Use the x64 native tools environment and add `/p:EnableASAN=true` to a separate Release build to run MSVC AddressSanitizer. The native Unix driver accepts `-p:Sanitize=true`. Visual Studio loads the shared Natvis definitions for pipeline definitions, tool paths, command options and parser position.

See [qualification reporting](milestone-7-eng05-qualification.md) for opt-in controls and TRX outcomes.

Each Windows domain test project produces a Microsoft Native Unit Test DLL discoverable in Visual Studio Test Explorer. The provisioning and CLI suites exercise preparation and child-process activation with controlled fixtures in isolated worker roots. Run it from a non-elevated account on local NTFS. Linux and macOS exercise their native binaries through the same pytest CLI suite. Keep Python tooling, dependencies and tests under the root python directory. CI upgrades pytest from PyPI on each run.

EditorConfig covers encoding, line endings and indentation. clang-tidy checks native code during CI. PRs and pushes to main run native builds and tests on all three hosts plus formatting, static analysis and ASan. A squash commit on main that introduces a validated new version publishes those three tested binaries with checksums. See the [contribution and release workflow](../CONTRIBUTING.md) for version selection, merge checks and release retries.

## Formatting

From the repository root with Python 3.12 or later, Git and PowerShell 7 (`pwsh` on PATH):

```sh
python -m pip install -r python/formatting/requirements.txt
python -m python.formatting.check_format
```

CI runs the same read-only command. It checks Git-tracked source and new files that Git does not ignore. Install the pinned formatters in the Python environment used for the check. If you create a virtual environment in the checkout, put it under the ignored `out/` directory.

Leave a blank line between a completed control block and the next statement in its enclosing body, and separate adjacent function definitions. Keep continuation branches attached to the original block.

| Source | Block and function style |
| --- | --- |
| C++ | Use braces around control bodies. Format with clang-format 22.1.3, then run `python -m python.formatting.block_spacing --fix` to insert missing blank lines. Keep `else`, `catch` and a do-loop's trailing `while` attached. |
| Python | Use a colon and an indented suite. Format with `ruff format python`, then resolve any remaining blank-line diagnostics. Keep `elif`, `else`, `except` and `finally` attached. |
| Bash and POSIX shell | Use `then`/`fi`, `do`/`done`, `case`/`esac` and braces for function bodies. Use shfmt with two spaces and the script's dialect. Keep `elif` and `else` attached. |
| PowerShell | Use brace-delimited bodies. The PowerShell parser checks spacing without running the scripts. Keep `elseif`, `else`, `catch`, `finally` and a do-loop's trailing `while` or `until` attached. |

GitHub Actions `run` steps follow their selected shell. Use a literal YAML block (`run: |`) for multiline scripts and set `shell` when the runner is specified by an expression or label list and the job supplies no shell default.

Enable validation in the same change that introduces the first real source file or workflow script in a new language. For Windows batch, use parenthesized `if` and `for` blocks, keep `) else (` together, and blank-line separate completed blocks from the next command and label-based subroutines from one another. Introduce batch validation with the first `.bat`, `.cmd` or workflow `shell: cmd` script. For TypeScript, require braces on control bodies, keep `else`, `catch`, `finally` and the trailing `while` attached, and use a blank line after a completed block and between functions. Integrate its formatter and any syntax-aware spacing check when the first TypeScript source lands. Apply the same principles using the native block delimiters and attached branch syntax of any other newly introduced language.

## Host binaries and game targets

| Planned initial host | Native artifact | Release validation |
| --- | --- | --- |
| Windows 11 x64 | PE executable built with MSVC v145, static release CRT | Run on a clean machine without Visual Studio. Exercise process trees, paths, exit codes and a Win64 UE fixture. |
| Ubuntu 22.04 x86-64 | ELF executable built on the oldest supported sysroot with Clang | Record minimum glibc/libstdc++ dependencies. Run on the baseline and a newer runner, then package the Linux fixture. |
| macOS 14 arm64 | Mach-O executable built with Apple Clang and an explicit deployment target | Build the release with `MACOSX_DEPLOYMENT_TARGET=14.0`. Run on the lowest supported OS, sign and notarize distributed binaries and package the macOS fixture. |

The IDE and MSBuild project model are shared. Each native compiler/linker emits the format and ABI for its operating system. A Windows build cannot establish Linux or macOS runtime compatibility. The CLI's host architecture, the engine build host, and the game package target are separate dimensions in the test matrix. Console and mobile package support depends on the engine adapter and SDK regardless of where Dark Hephy was authored.

## Implementation layout and dependencies

| Area | Responsibility and dependency direction |
| --- | --- |
| `src/language` | Syntax tree, binding, formatter and schema diagnostics. Pure library, used by CLI and language server. |
| `src/core` | Resource and operation types, plan, execution state, results and effect policy. Depends on language and platform abstractions. |
| `src/platform` | Filesystem, process groups, clocks, secure handles, file locks and atomic writes. OS-specific code stays here. |
| `src/engines/unreal`, `src/providers` | Typed adapter implementations. Depend on public core interfaces. Core has no Unreal headers or engine SDK dependency. |
| `src/cli`, `src/lsp` | Compose built-ins and host services. No independent language semantics. |
| `extensions/vscode`, `sdk`, `tests` | Thin editor client, extension protocol/conformance suite and product fixtures. |
| `examples`, `docs`, `build` | User examples, design/handbook and versioned MSBuild inputs. |

The tree above describes the original v1 design. For the 0.7.0 refactor, use the [Milestone 7 ownership and dependency matrix](architecture-ownership.md) for the current baseline and the target library boundaries. Native targets belong to the solution. Pin third-party versions, provenance and redistribution terms with the release inputs. Keep editor build dependencies under the extension project. Package the executable, language catalogs, built-in provider descriptors and licenses per host. Distribute a digest manifest and signature with each archive. Native tests use temporary checkouts and a test provider before requiring licensed engine installations.

OS abstraction tests cover spaces and non-ASCII paths, case differences, symlink/reparse-point containment, atomic rename on one volume, child cancellation and reaping, environment filtering, newline-independent digests and concurrent workspace locking. Run CLI smoke tests from a fresh home with no project-installed tools. Release jobs record exact compiler, linker, SDK and supported runtime versions alongside their artifacts.
