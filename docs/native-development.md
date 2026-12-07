# Native development and delivery

Open [DarkHephy.sln](../DarkHephy.sln) in Visual Studio on Windows. The checked-in C++ project uses MSBuild, MSVC v143, the Windows 10/11 SDK and C++20. Install the Desktop development with C++ workload and the v143 x64 build tools. Visual Studio is the primary development and debugging environment. The native executable currently implements `--help` and `--version`; the product commands specified elsewhere are implementation milestones.

## Build the current scaffold

From a Visual Studio Developer PowerShell at the repository root:

```powershell
msbuild DarkHephy.sln /m /p:Configuration=Release /p:Platform=x64
.\out\windows-x64\Release\darkhephy.exe --version
```

For Linux or macOS, check out the same revision on the target host. Install a .NET SDK with MSBuild for the **build machine**, plus a native C++20 compiler and SDK. On macOS install the Xcode command-line tools and select the active SDK. Both drivers import [one list of source files](../build/sources.props). A .NET runtime is unnecessary for running the resulting C++ binary.

```sh
dotnet msbuild build/native.proj -p:Configuration=Release
# On Linux
./out/linux/Release/darkhephy --version
# On macOS
./out/macos/Release/darkhephy --version
```

The Unix driver invokes `clang++` on its host (Apple Clang on macOS) and accepts `-p:Compiler=/path/to/clang++`. It builds the small current source list directly. Introduce incremental object compilation and separate test targets when the project has multiple libraries. Keep the source manifest shared. Developers can drive these native jobs from Windows through a provisioned Linux or Mac builder. The Windows solution currently builds the Windows executable. No project-generation phase is required. [Microsoft C++ toolchain support](https://learn.microsoft.com/en-us/cpp/build/clang-support-msbuild) · [Apple command-line tools](https://developer.apple.com/documentation/xcode/installing-the-command-line-tools/)

## Host binaries and game targets

| Planned initial host | Native artifact | Release validation |
| --- | --- | --- |
| Windows 11 x64 | PE executable built with MSVC v143, static release CRT | Run on a clean machine without Visual Studio. Exercise process trees, paths, exit codes and a Win64 UE fixture. |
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

The tree above is the intended decomposition as code lands. Native targets belong to the solution. Pin third-party versions, provenance and redistribution terms with the release inputs. Keep editor build dependencies under the extension project. Package the executable, language catalogs, built-in provider descriptors and licenses per host. Distribute a digest manifest and signature with each archive. Native tests use temporary checkouts and a test provider before requiring licensed engine installations.

OS abstraction tests cover spaces and non-ASCII paths, case differences, symlink/reparse-point containment, atomic rename on one volume, child cancellation and reaping, environment filtering, newline-independent digests and concurrent workspace locking. Run CLI smoke tests from a fresh home with no project-installed tools. Release jobs record exact compiler, linker, SDK and supported runtime versions alongside their artifacts.
