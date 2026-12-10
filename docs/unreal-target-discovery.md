# Unreal target discovery

`discover_unreal_targets(engine_root, project, host)` reads the project and engine once and reports the discovered targets and a matrix of exact build and package variants with automatic and named requests. Use `qualify(BuildSpecification)` to get the decision for a request. An eligible result carries the selected target name, declared role and rules or receipt path. A blocked result identifies the requested variant and gives the eligible alternatives for the same operation. Target names and configurations stay exact.

| Result | Meaning |
| --- | --- |
| Eligible | The project and engine evidence cover the exact variant. |
| Unsupported | A portable rule, a known project rule or the installed matrix excludes the variant. A missing payload explicitly required by the installed matrix also blocks the request. |
| Ambiguous | More than one known target declares the requested role, or the chosen name has conflicting definitions. |
| Unknown | The required metadata is missing, unreadable, inconsistent or requires evaluating Unreal rules. |

For a native project, discovery reads the descriptor and `Source` rules. It checks the association between the file name and its named `TargetRules` class and uses the constructor's literal `TargetType`. It handles standard generated constructor forms, literal platform and configuration attributes, and explicit Shared or Unique build environments. Conditional rules, custom base classes, project extension roots and generated rules can require additional evidence. When multiple targets declare the requested role, provide an exact case-sensitive `target` in the build specification. The chosen name must also be unique when compared case-insensitively, and unresolved project evidence can block even an exact name. An installed build cannot use a target that requires a Unique build environment.

For a content-only project, discovery looks for Unreal's stock Game, Editor, Client and Server targets. A stock receipt must identify the target, role, platform, architecture, configuration and engine changelist, and point to an existing launch product. Projects with plugin or crypto settings that may require a temporary native target are inconclusive. Source-built engines are identified by the built UBT assembly and accompanying source project without the installed-build marker. Native source-built eligibility also checks the UBT registration source for the requested platform. Installed builds use the role, configuration, architecture and project type in `InstalledPlatformConfigurations`, together with any required payload path. Uninterpreted installed platform overrides leave the matrix unknown.

Project Program targets require a literal `TargetType.Program`, an identifiable launch module with one project build rule, and a source-built engine with native UBT platform registration, the UBT assembly and one bundled .NET host. Installed distributions are ineligible for project Program compilation even when their matrix includes a Program row. Program requests never qualify for packaging.

The native desktop profiles are Win64 x64, Linux x64 and Mac arm64. Packaging additionally checks for a Development Editor for cooking and the installed editor command, AutomationTool and bundled .NET paths. Discovery opens no engine process, compiles no rules and writes no project or engine files. Module and plugin compatibility, SDK selection, compilation, cooking, staging and boot remain separate checks. The format 1 CLI checks declarations offline. Named `doctor` and `plan` read this metadata for build steps and packages with explicit build fields. One discovery supplies exact target decisions for all such steps in a workflow. Engine environment recipes remain qualified separately for the seven exact Windows x64 Launcher builds. A standalone custom recipe can be inspected on any supported host. The CLI executes eligible build requests after environment verification. Qualified package variants execute under the existing environment and verification rules. [Standalone compilation and its evidence](workflows.md#compile-an-unreal-target)

## Windows x64 observation

The opt-in native test verified the exact AUD-02 identity and evaluated 40 build and package requests per project on each engine. The native fixture declares four distinct role targets. The content-only fixture uses engine stock targets. Both fixtures produced the same eligibility matrix on all seven installs.

| Epic Launcher engine | Changelist | Editor BuildId |
| --- | ---: | ---: |
| 5.3.2 | 29314046 | 27405482 |
| 5.4.4 | 35576357 | 33043543 |
| 5.5.4 | 40574608 | 37670630 |
| 5.6.1 | 44394996 | 43139311 |
| 5.7.4 | 51494982 | 47537391 |
| 5.8.4 | 58902052 | 55116800 |
| 5.9.0 Preview 2 | 60738873 | 60738873 |

All seven have `InstalledBuild.txt` and five relevant Win64 x64 rows in `Engine/Config/BaseEngine.ini`. The Game rows list DebugGame, Development and Shipping. The Editor rows list DebugGame and Development. The five matching `UnrealGame` and `UnrealEditor` receipts identify the requested configuration and point to existing executables. The DebugGame Game matrix row uses the Development receipt as its required installed-engine payload. The content-only check separately verified the DebugGame receipt and executable.

Game was eligible for build and package in those three configurations. Editor was eligible for build in the two listed configurations. Editor packaging was rejected by portable validation. Game Debug and Test, Editor Debug, and every Client and Server combination were unsupported. The matrix supplies no Win64 x64 Client or Server entries on these builds. Explicit Client and Server rules in the native fixture did not change the result. Real Client and Server qualification needs a different engine distribution with those variants, and a native project that declares those roles or a content-only fixture backed by matching stock targets. Only synthetic fixtures exercised the source-built path. Linux and macOS engines were unavailable for this qualification. [AUD-02 package execution evidence](unreal-package-qualification.md#relocated-install-results)

The 0.2.4 CLI probes used a temporary content-only descriptor with the same seven installations. Named `plan` and `doctor` selected `UnrealEditor` for DebugGame and `UnrealGame` for Development and Shipping in one workflow. Server requests reported the installed matrix restriction. Validation inspection found the editor, AutomationTool and bundled .NET host on all seven. These probes used read-only metadata and tool inspection.

## Reproduce the metadata check

Build the MSBuild Release solution and run the opt-in test. Set the root to the common directory containing the installs in `UE_5.x/UE_5.x` folders, as on the AUD-02 host. The test checks the exact identity of each installation. Standard tests use deterministic fixtures and require no Unreal installation.

```powershell
$env:DARKHEPHY_QUALIFY_TARGETS_ROOT = 'D:/EpicGames/UE'
vstest.console.exe out/windows-x64/Release/unreal_test.dll /Settings:build/tests.runsettings /TestCaseFilter:FullyQualifiedName~ReadsExactAud02InstallationsWhenRequested
```

The [HarborGame fixture reproduction](unreal-fixture-reproduction.md) provides versioned project rules and isolated discovery variants for new runs.
