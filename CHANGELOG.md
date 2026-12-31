# Changelog

These sections track versions in source. Published builds appear in [GitHub Releases](https://github.com/ocarizr/dark-hephy/releases).

## 0.6.37

### Changed

- Use one receipt-and-pin validation path for retained UGS Editor bundles and application updates.

## 0.6.36

### Fixed

- Honor cancellation before submitting a staged Perforce archive. A later run can verify and reuse the pending upload.

## 0.6.35

### Fixed

- Preserve the managed worker restart exit code when flushing its CLI report fails.

## 0.6.34

### Fixed

- Report a CLI I/O failure when buffered output cannot be flushed. Preserve the primary command error and its exit code.
- Identify unreadable and oversized retained receipts as UGS resume errors.
- Skip redundant Windows static-library rebuilds when inputs are unchanged. Wake Windows process supervision promptly when the leader exits while continuing to wait for its descendants.
- Reduce incremental Windows build overhead by scoping object-name evaluation to project sources and reusing paths during include-map validation.
- Avoid repeated Windows solution build requests for header-only projects. Schedule those prerequisites earlier in the solution.

## 0.6.33

### Changed

- Native development checks enforce typed error propagation, narrowly reviewed dependency exception handling, and checked filesystem effects. Git scratch-name generation and Unreal manifest conversion limit exception translation to the dependency calls.
- Executable inspection reports unreadable files separately from missing or unsupported executables. Git preserves unknown cleanliness when inspection fails.

## 0.6.32

### Changed

- Application, execution, production composition, and CLI rendering carry checked failures through all six commands. Runs retain the first failure, the status of attempted steps, and the evidence already collected.

## 0.6.31

### Changed

- Artifact verification and publication carry checked failures through ZIP export, local directory and SMB delivery, HTTP confirmation, and UGS replay. Interrupted file copies stop at the next checkpoint and reclaim their partial output.
- Engine adapters carry typed failures through target qualification, Unreal discovery and setup, build and package evidence, and UGS producer callbacks. Smoke and packaging retain their existing outcome and report formats.

## 0.6.30

### Changed

- Adopt checked native results for platform I/O, process supervision, environment readiness and Git evidence. Preparation and Perforce propagate typed results through selected validation and observation paths.

## 0.6.29

### Changed

- Core native operations return typed failures for invalid definitions, build requests, policy rules, workflow plans and model metadata. CLI diagnostics and exit codes stay compatible.

## 0.6.28

### Added

- Added a shared C++20 result and typed error contract for native contributors, with debugger views and an exception migration inventory.

## 0.6.27

### Changed

- Disable runtime type information in native Windows and Linux builds. macOS keeps RTTI for typed exceptions from the system C++ runtime. C++ exceptions stay enabled on all hosts.

## 0.6.26

### Changed

- Package plans own typed project snapshots. Editor plans carry either changelists for display or the full source evidence required to build, resume, and export a UGS bundle. Native callers can use the typed `project_snapshot` field and construct Editor stamps with `EditorSourceStamp::from_summary` or `editor_source_stamp`.

## 0.6.25

### Changed

- Moved native test sources and Python development tools to responsibility-based paths. Update automation that invokes renamed entry points, including `python/build/native_parity.py` and `python/release/classify_version.py`. Install each Python dependency set from `requirements.txt` in its owning directory.
- The engineering quality gate now checks source naming, layout, path collisions and canonical native include visibility.

## 0.6.24

### Changed

- Name native production files by responsibility within their owning projects. Native contributors can use the [migration inventory](docs/cpp-01-migration-inventory.md) to update renamed public includes, such as `<workflow/planning.hpp>`.

## 0.6.23

### Changed

- Native contributors now include public headers by project and path, such as `<models/version.hpp>`. Project-scoped MSBuild include views resolve those names to the tracked headers.

## 0.6.22

### Changed

- Update Visual Studio debugger views for workflow, engine evidence, provisioning, and artifact publication. Hide credential-bearing data and private process payloads in these views.

- Validate the Natvis schema and its Windows build registrations in CI. Clear the tracked engineering debt and require a zero-debt health check.

## 0.6.21

### Added

- Add native second-engine conformance coverage for the shared workflow, including qualified build and package evidence, completed Smoke, and rejection of unsupported strict packaging.

## 0.6.20

### Fixed

- Require a completed, passing Unreal Smoke report with at least one executed test. Invalid or incomplete evidence stops the workflow even when Unreal exits successfully.

## 0.6.19

### Changed

- Isolate UnrealGameSync archive delivery, verified reuse, application updates, and configuration in a dedicated distribution library.

## 0.6.18

### Changed

- Separate Unreal tool commands from build receipts, ordinary package outputs, and strict package inventory and boot verification.

## 0.6.17

### Changed

- Separate Unreal project discovery, engine identity, target selection, packaging capability checks, and prerequisite inspection from operation execution.

## 0.6.16

### Added

- Report Git project workspace cleanliness in doctor, plan, and local build and selected package receipts.

### Changed

- Isolate Git source observations and Perforce source and scoped UGS archive effects in separate native adapters.

## 0.6.15

### Changed

- Isolate directory and SMB publication and HTTP delivery in separate native adapters. Preserve existing receipts, archive verification, and replay behavior.

## 0.6.14

### Changed

- Separate artifact verification, ZIP generation, and publication receipt policy from delivery effects. Keep existing publication formats and replay behavior.

## 0.6.13

### Changed

- Organize the native sources, tests and Python tooling by owning project or purpose. Update contributor and qualification commands to use their new paths.

## 0.6.12

### Changed

- Isolated the CLI command interface from native workflow adapters and startup wiring.

## 0.6.11

- Extract ordered workflow execution into a native library with cancellation, typed step outcomes,
  and engine evidence tied to the current operation output.

## 0.6.10

- Route all six CLI commands through Application use cases. Preserve command output, exit codes, and receipts.
- Add isolated native command tests for validation, planning, authorization, execution handoff, and file writes.

## 0.6.9

### Changed

- Separate engine description, probing, operation lowering, and evidence collection. Route Unreal operations through typed contracts while preserving existing plans, invocations, and receipts.

## 0.6.8

### Changed

- Separate read-only environment readiness from authorized provisioning, machine continuation, and child activation.

## 0.6.7

### Changed

- Separate workflow planning from engine naming, publication transport, and source inspection while preserving plan output and receipt identities.

## 0.6.6

### Changed

- Separate definition binding, typed inputs, variable and module resolution, and operator profile reading within the native Language library. Existing definitions and profiles keep their public behavior.

## 0.6.5

### Changed

- Parse both definition formats and module syntax in the Syntax library. The definition reader consumes the parsed syntax and preserves existing diagnostics.

## 0.6.4

### Changed

- Share host process, environment and storage operations across the CLI and adapters. Cancelling a running tool stops its child process group, including descendants that outlive the original tool process.

## 0.6.3

### Changed

- Separated shared source locations and operation facts from bound definition models.
- Typed scene references and consolidated the qualified Unreal source revision used by environment recipes, Perforce verification and package reports.

## 0.6.2

### Changed

- Organize the native and Python test suites around the behaviors they qualify. Qualification reports show skipped cases with reasons and fail explicitly requested cases whose prerequisites are missing.

## 0.6.1

### Changed

- Build the same native domains from a shared MSBuild inventory on Windows, Linux and macOS. Health checks verify evaluated membership and dependencies, inspect built static archives and compile public headers independently.

## 0.6.0

Milestone 6 qualifies Unreal Engine 5.9.0 workflows for Windows x64 build workers, QA package delivery, and precompiled Editor delivery through UnrealGameSync. See the [acceptance matrix](https://github.com/ocarizr/dark-hephy/blob/main/docs/milestone-6-acceptance.md) for versions, exercised environments, and evidence.

### Added

- Inspect the native .NET Framework SDK for pinned UE 5.9.0 source builds. Use approved, pinned Microsoft payloads for unattended provisioning through Editor, Client, and Server workflows. Recover across a worker restart and reuse satisfied requirements on prepared workers.
- Export strict packages as independently verified ZIP or ZIP64 archives. Name packages using build context and typed public inputs. Publish immutable copies or moves to local and SMB directory stores with an optional latest pointer.
- Publish verified archives using HTTPS POST and PUT with raw, multipart, or JSON bodies, pinned bearer authentication, idempotency keys, and response digest and byte-count verification.
- Reuse named content policies with Editor content, restricted path, and unlisted map rules. Report findings for prototype QA or block production packages before publication. The qualified Win64 Game matrix covers Pak and IoStore on Launcher and pinned source UE 5.9.0.
- Verify Perforce project and Engine source provenance, track project and code changelists separately, produce and publish symbol-free UGS Editor bundles, and generate stock UGS archive discovery settings. Publish independently versioned UGS application archives to preview and live, and resume publication from verified producer evidence.

### Changed

- Carry typed build, strict package, and content-policy evidence into publication receipts while preserving existing directory-tree drops and format 1 inputs.
- The Jenkins, Horde, TeamCity, and CircleCI examples share a typed policy-aware QA ZIP workflow. The operator guide covers scoped grants, evidence retention, failures, and separate source build and UGS jobs.

### Fixed

- Include the enabled Python plugin's pinned runtime scripts and required lifecycle helper in precompiled Editor bundles. Stock UGS installed the corrected 43,600-file bundle and ran embedded Python 3.13.17 on a compiler-free artist worker.

**Limitations**

- Live qualification is scoped to the recorded Windows x64 UE 5.9.0 builds and provider combinations. Real ZIP64 boundary tests used controlled local fixtures. The CI adapters are examples with local contract coverage.
- Timing Insights and Render Resource Viewer still assert on the pinned Engine. The two Sequencer Scripting startup diagnostics also reproduce on the producer. The embedded Python smoke passed.

## 0.5.17

- Include the embedded Python plugin's required runtime scripts in precompiled UnrealGameSync Editor bundles.

## 0.5.16

- Preview and generate UE 5.9 project archive discovery settings. Resume verified Editor and UnrealGameSync application publication from pinned producer evidence without repeating source preparation or compilation. [Configure UnrealGameSync](docs/ugs-perforce-publication.md#configure-editor-archive-discovery)

## 0.5.15

- Add protected Perforce publication for verified UnrealGameSync Editor bundles and a dedicated Win64 UnrealGameSync application update pipeline with live and preview channels.

## 0.5.14

### Added

- Produce a verified Win64 Development Editor ZIP for UnrealGameSync from an attested UE 5.9 Perforce stream. Record the stream-wide code changelist independently of the project changelist used for game packages. [UGS editor bundles](docs/ugs-editor-bundles.md)

## 0.5.13

### Added

- Inspect synced Perforce project revisions and code changes on Windows workers. Resolve verified project changelists in package names and retain them in publication receipts. Recognize the pinned UE 5.9.0 Perforce source import using external operator evidence. [Perforce source identity](docs/perforce-source.md)

## 0.5.12

### Added

- Enforce content policies on qualified Unreal packages before ZIP export and publication. Report findings can explain specific strict inventory extras, while block findings stop the package and retain evidence. Verified directory and HTTP drops carry the content report digest and warning counts. [Qualify packaged content](docs/workflows.md#review-packaged-content)

## 0.5.11

### Added

- Detect Unreal editor, graybox and project-restricted assets in shipped Win64 Game packages on qualified UE 5.9.0 installations. Standalone selected-scene runs write a content report for Pak and IoStore and can report or block shipped maps outside the selected scene list. [Review packaged content](docs/workflows.md#review-packaged-content)

## 0.5.10

### Added

- Verify selected-scene Win64 Game inventory in legacy Pak and IoStore on UE 5.9.0 Launcher and the pinned 5.9.0 source checkout. Format 2 can select a container or keep the project's setting, including when exporting a verified ZIP. [Package container selection](docs/workflows.md#package-an-unreal-target)

## 0.5.9

### Added

- Declare reusable format 2 content policies and inspect each package's policy with `check` or `plan`. Execution stops before setup when a package selects a policy because enforcement is unavailable. [Content policies](docs/language-format-2.md#content-policies)

## 0.5.8

### Added

- Add a reproducible Harbor qualification for verified ZIP publication to SMB shares and private studio HTTPS endpoints, including independent archive readback and a test receiver. [Artifact publication qualification](docs/artifact-publication-acceptance.md)

## 0.5.7

### Added

- Publish verified ZIP and ZIP64 packages to operator-approved HTTPS APIs using POST or PUT. Configure raw, multipart, or JSON bodies and optional version-pinned bearer authentication. Successful uploads require remote digest and byte-count confirmation. [HTTP artifact publication](docs/providers.md#http-artifact-publication)

## 0.5.6

### Added

- Publish verified ZIP and ZIP64 packages as immutable directory drops on local Windows storage and qualified SMB shares. Format 2 pipelines can choose copy or move, optionally update a latest pointer, and use a version-pinned secret for explicit UNC authentication. [Shared-folder archive publication](docs/providers.md#shared-folder-archive-publication)

## 0.5.5

### Added

- Export a strict Win64 package to a local ZIP or ZIP64 archive with `archive = zip`. Reopen and verify the archive against the staged file inventory before committing it, and report the archive SHA-256 separately from the package content identity. [Verified ZIP exports](docs/providers.md#verified-zip-exports)

## 0.5.4

### Added

- Name format 2 package artifacts with a literal, a public string variable or a template using per-package build context and public inputs. Plans and package reports show the resolved name. Directory publication preserves existing keys, drop paths and receipts. [Package naming](docs/language-format-2.md#package-artifact-names)

## 0.5.3

### Changed

- Carry typed product, build origin and strict package evidence into publication. The directory provider preserves existing drop paths, receipt bytes and replay behavior. [Artifact providers](docs/providers.md#artifact-stores)

## 0.5.2

### Changed

- Qualify unattended provisioning from a cold Windows worker through HarborGame Editor and ordinary Win64 Development Client and Server packages. The same candidate managed both approved Microsoft installers and verified warm and setup-free reuse on the pinned UE 5.9.0 source checkout. [Provisioning acceptance](docs/provisioning-acceptance.md#milestone-6-phase-a)

## 0.5.1

### Added

- Report the .NET Framework SDK selected by UnrealBuildTool for Win64 Editor builds and packaging on the pinned UE 5.9.0 source checkout. Managed setup can install the pinned Microsoft .NET Framework 4.8 Developer Pack with a separate operator grant. Both worker stages verify the SDK before continuing. [Source prerequisite guide](docs/unreal-source-prerequisites.md)

## 0.5.0

### Added

- Qualify managed provisioning for the pinned UE 5.9.0 source checkout on Windows x64. Named doctor and plan report machine and checkout prerequisites. With an approved offline layout and matching operator grants, the administrator phase installs or reuses MSVC and the Windows SDK. The standard worker prepares checkout tools and builds HarborGame Editor and ordinary Win64 Development Client and Server packages.
- Provide an unattended CI handoff between administrator and standard workers on the same guest. The worker image must already include the .NET Framework SDK. The VM qualification verified cold toolchain installation, then completed the build and package runs after the operator supplied that baseline SDK. It also verified zero installer launches on a warm repeat and a prepared Client run with setup omitted. [Provisioning acceptance](docs/provisioning-acceptance.md)

### Fixed

- Recognize a full Windows restart during managed provisioning recovery even when the boot environment GUID stays unchanged. An administrator must re-probe the worker before a standard job can continue. The disposable VM exercised the recovery requirement after an installer requested a reboot and after an interrupted install.

## 0.4.6

### Added

- Serialize managed Windows prerequisite installation across jobs and recover from interrupted or partial work using fresh prerequisite inspection. Restart-required runs return exit 4 and block source execution until Windows restarts and the administrator phase verifies recovery. [Operator and CI handoff](docs/unreal-source-prerequisites.md#outcomes-and-continuation)

## 0.4.5

### Added

- Run the pinned Win64 UE 5.9.0 source workflow through separate machine and standard-worker phases. Recheck the source identity and machine prerequisites through checkout preparation and verify readiness before each dependent engine step. [Operator handoff](docs/unreal-source-prerequisites.md#run-managed-machine-setup)

## 0.4.4

### Added

- Prepare and approve a pinned offline Visual Studio Build Tools and Windows SDK layout for the Win64 UE 5.9.0 source workflow. Verify the full layout digest before launch and independently inspect each component supplied by a shared installer. Vendor installation and the post-install UBT build await disposable-worker qualification. [Operator recipe](docs/unreal-source-prerequisites.md#prepare-the-microsoft-offline-layout)

## 0.4.3

### Added

- Execute approved unattended Win64 prerequisite installers during a separate administrator-only setup phase. Recheck the recipe, protected inputs and component evidence, report restart or failure, and resume the workflow under a standard worker after successful verification. [Managed machine setup](docs/unreal-source-prerequisites.md#run-managed-machine-setup)

## 0.4.2

### Added

- Preview managed Win64 machine installs for selected workflows on the qualified Unreal Engine 5.9.0 source checkout. A schema 1 operator profile can name pinned installer recipes and grant each recipe for one component, revision and platform. Doctor and plan show checkout actions and proposed machine installs. Run blocks before setup when a managed machine install is needed. [Operator profile and plan example](docs/unreal-source-prerequisites.md#preview-a-managed-machine-install)

## 0.4.1

### Added

- Inspect the Win64 `engine.default` recipe for the official Unreal Engine 5.9.0 source checkout in named doctor and plan. The recipe identifies the checkout by its Git revision and CL 0 before the editor is built. It reports the machine and checkout prerequisites for the selected operations. [Source recipe and fresh-worker baseline](docs/unreal-source-prerequisites.md)

## 0.4.0

### Added

- Write format 2 workflows with immutable global and pipeline-local bindings, local modules with private helpers and explicit exports, and typed defaults for public parameters and resource references.
- Override public inputs with repeatable CLI and CI arguments or a declared environment source. Effective values resolve once per invocation in CLI/CI, environment, default order. Interpolate public scalar values into compatible strings, including artifact destinations. Validate resolved values and authorized destinations before workflow execution.
- Pass an exact version of an Azure Key Vault or AWS Secrets Manager text secret to its operator-approved consumer. The secret value travels in the consumer process environment and stays out of commands, plans, receipts and captured logs.
- Run the same typed Harbor QA pipeline locally and through the Jenkins, Horde, TeamCity and CircleCI worker examples. The qualification verified strict Win64 HarborGame Development and Shipping inventory and replayable directory publication on Epic Launcher Unreal Engine 5.9.0 final, CL and editor BuildId 61469031. Both runs omit boot. The worker qualification uses disposable local CI harnesses and the provider contracts use offline canaries and SDK mocks. See the [Milestone 4 acceptance matrix](docs/var05-acceptance.md).

### Changed

- The new Harbor QA examples are opt-in. Studio Validation keeps its existing recipe inputs. Existing format 1 and earlier format 2 definitions keep their syntax and behavior.

## 0.3.10

### Added

- Interpolate immutable public values in format 2 string templates, including typed string defaults, module values and artifact destinations. Resolve and validate the effective values before workflow execution.

## 0.3.9

### Added

- Supply typed format 2 parameters through repeatable CLI and CI inputs, explicitly declared environment variables, or defaults. Check definitions offline with required parameters.
- Declare named Azure Key Vault and AWS Secrets Manager stores and use their text secrets in individual operator-approved consumer steps.

## 0.3.8

### Added

- Define immutable format 2 parameters with typed defaults and use scoped values in compatible fields, including package scene entries and publication destinations. Defaults can read forward declarations and imported module exports.

## 0.3.7

### Added

- Check immutable format 2 variables in entry files, pipeline scopes and explicitly imported local modules. `let` initializers accept strings, booleans, signed integers and variable references. Workflow field values are unchanged.

## 0.3.6

### Added

- Plan and prepare missing Unreal source-checkout tools during a leading `setup` step on Windows x64. Named plan and doctor show the checkout commands, and the run verifies the prepared tools before executing the pipeline.

- Qualify ordinary Win64 Development packages for the named HarborGame Client and Server targets on the official Unreal Engine 5.9.0 source release. The opt-in test checks named doctor and plan, AutomationTool completion, exact target receipts and matching staged and archived executables.

## 0.3.5

### Added

- Qualify strict selected-scene Win64 Game legacy Pak packages on Epic Launcher Unreal Engine 5.9.0 final, CL and editor BuildId 61469031. Verify first-world boot for Development and DebugGame, check Shipping inventory without boot, and publish each verified configuration to a directory QA store.

## 0.3.4

### Changed

- Scaffold format 2 with `darkhephy init` and use format 2 in the shipped project and CI examples, walkthroughs and qualification definitions. Existing format 1 definitions remain supported.

### Added

- Document how to migrate quoted enums and resource names to format 2 while preserving workflow behavior.

## 0.3.3

### Added

- Bind format 2 references in the namespace selected by each field. Diagnostics point to the original UTF-8 byte, distinguish unknown names from names declared in other namespaces, and list candidates of the expected kind.
- Report format 2 inheritance cycles at the closing parent reference and conflicting inherited pins at the local version. Offline checks cover environment declarations even when no pipeline selects them.

## 0.3.2

### Added

- Read format 2 definitions through the CLI. Use bare enum and provider IDs and explicit resource references such as `@qa` and `@engine.default`. Format 1 definitions retain their existing syntax and defaults.

## 0.3.1

### Added

- Specify format 2 of the .dh language, including typed values, resource references and equivalent Harbor examples. This release ships the specification only. The CLI continues to accept format 1.

## 0.3.0

### Added

- Compile Unreal targets independently with format 1 build steps. Select role, configuration, platform and an optional exact target name. Successful standalone builds retain a UBT manifest, matching receipt and verified binary paths.
- Build, cook, stage and archive Game Development, DebugGame and Shipping variants in one pipeline on qualified workers. Bare Game Development packaging and the existing preflight workflow keep their defaults.
- Inspect the exact target and workflow-scoped environment in named doctor and plan. Reports identify the engine distribution and available source tools, and unsupported requests stop before setup and engine execution.
- Publish verified Win64 legacy Pak Game packages in Development, DebugGame and Shipping. Each publish binds to the preceding strict package and uses its full build identity and staged file evidence. Matching receipts replay, including historical Development drops.

### Changed

- Qualify exact target metadata and environment readiness on seven Windows x64 Launcher builds from UE 5.3.2 through UE 5.9.0 final. Real Game DebugGame compilation and packaging passed on UE 5.8.4. Ordinary Game Shipping passed on UE 5.8.4 and UE 5.9.0 final.
- Qualify Editor Development through Dark Hephy on Launcher UE 5.8.4 and provisioned UE 5.9.0 source. The source fixture also compiled Game, Client, Server and Program in Win64 Development.
- Keep strict legacy Pak verification on the previously qualified Launcher fingerprints through UE 5.8.4. Shipping supports inventory verification and publication with boot omitted. Source Client and Server packaging remains unverified because the tested checkout lacks AutomationTool. LyraEditor passed direct UBT while Dark Hephy refused unresolved target rules. Linux and macOS Unreal execution remain outside this milestone's qualified scope.
- Document the evidence matrix, release boundaries and optional compile and Shipping workflows in the Windows CI example. See the [Milestone 3 qualification](https://github.com/ocarizr/dark-hephy/blob/main/docs/build-qualification.md).

## 0.2.11

### Added

- Extend opt-in UE 5.9.0 source compilation qualification with exact target and engine identity checks, build receipts and Win64 binary verification. Include the separate HarborTool Program build and distinguish Dark Hephy's Lyra target discovery from the external UBT probe.

### Fixed

- Build the HarborTool console fixture with Unreal's program entry-point headers and its standalone module dependencies.

## 0.2.10

### Added

- Discover Unreal source checkouts before their tools are built. Doctor and planning report source revision when available, generated files and tool evidence, and operation-specific prerequisites.

### Changed

- Recognize UE 5.9.0 final CL and BuildId 61469031 for Win64 environment inspection. Retire Preview 2 from active recipes and strict packaging. Strict packaging qualification remains available on the previously qualified UE 5.3.2 through 5.8.4 builds.

## 0.2.9

### Added

- Select exact Unreal target names in format 1 build and package steps. Planning checks the requested role and variant, and named packages verify the staged executable against its receipt before they can succeed or publish.
- Compile standalone Unreal Program targets when source-built engine metadata and project rules establish eligibility. Record the Program launch executable and matching target receipt.

## 0.2.8

### Added

- Add reproducible Unreal qualification projects with native role targets, runtime and editor modules, a custom plugin, and generated maps. Include isolated discovery variants and opt-in qualification tests for Launcher, source engines, and external Lyra checkouts.

## 0.2.7

### Added

- Publish strict selected-scene Win64 Game packages in Development, Shipping and DebugGame on qualified Unreal Launcher installations. Each publish uses its nearest preceding package. Shipping can publish with strict inventory and no boot request.
- Key new drops by resolved build identity and staged file evidence. Replays reuse matching receipts, including historical Development receipts, and preserve existing drops.

## 0.2.6

### Added

- Package eligible Unreal Game, Client and Server targets in Development, Shipping and DebugGame for the native platform. Ordinary explicit package steps keep separate staging, archive and command evidence.
- On qualified Win64 Launcher installations, selected-scene Game packages support strict Pak inventory in all three configurations. Development and DebugGame can verify boot from runtime logs. Verified QA publication continues to use the legacy package identity.

## 0.2.5

### Added

- Execute standalone Unreal builds for exact, eligible targets. The built-in `build` workflow compiles Game Development for the host. An existing pipeline named `build` takes precedence.
- Record each build command, outcome and receipt-backed binaries in the step output. Repeat builds verify the requested target's current products. Preflight retains the Editor build, validation and smoke-test sequence.

## 0.2.4

### Added

- Inspect exact Unreal build and package variants with `plan NAME` and `doctor NAME`. Text and JSON report each resolved role, configuration, native target platform and discovered target. Unreal reports unsupported, ambiguous and unknown requests before dependency planning. Execution of explicit variants is deferred.

### Fixed

- Check the editor, AutomationTool and bundled .NET for validation and automation-test readiness. Compiler and SDK requirements apply to builds and packages. UnrealPak applies to packages.

## 0.2.3

### Added

- Add read-only Unreal target discovery for native and content-only projects. The adapter qualifies exact build and package variants, reports evidence and blockers, and identifies ambiguous target roles. The seven AUD-02 Launcher builds were checked on Win64 x64. Client and Server require a distribution with those variants.

## 0.2.2

### Added

- Accept bare and block build steps and validate optional role, configuration and platform fields on build and package steps in format 1 pipelines. Offline checking applies native desktop and Editor restrictions. Named doctor, plan and run reject workflows using the new syntax before dependency inspection, setup or execution.

## 0.2.1

### Added

- Add a standalone C++ Build domain that resolves the role, configuration and native desktop target for build and package requests. Defaults are Game, Development and the supplied host platform. The resolver rejects cross-platform requests, Editor packaging and Editor Test or Shipping builds. The existing CLI does not expose the new specification yet.

## 0.2.0

### Added

- Define reusable build environments with exact custom tool and SDK pins. Qualified Unreal recipes inspect installed prerequisites for the selected workflow. Use named `doctor` and text or JSON `plan` to inspect readiness and preview preparation without changing the worker.
- Run against an externally prepared worker or opt into first-step `setup` to prepare missing custom dependencies under operator grants. The runtime verifies dependencies before engine work, exposes selected custom paths to children and records preparation and verification outcomes.

### Changed

- Document the environment workflow, release policy and Windows examples for Jenkins, Horde, TeamCity and CircleCI. The seven exact Epic Launcher builds passed host inspection and real asset validation. Windows x64 local NTFS is required for Dark Hephy provisioning. The operator supplies Unreal and its installed prerequisites. CI commands were exercised locally.

## 0.1.21

### Added

- Run pipelines with selected custom environments and an optional first-step setup. Reuse compatible tools and SDKs, prepare authorized missing dependencies on Windows x64, and verify the resulting environment before engine work. Child processes receive paths to selected custom tools and SDKs, and the run directory records preparation and verification outcomes.

## 0.1.20

### Added

- Prepare exact-version custom tools and SDKs through the Windows Provisioning library. It activates staged directories, extracts pinned USTAR archives and runs explicitly approved unattended installers. Setup previews report provider effects without writing or running a payload.

## 0.1.19

### Added

- Preview custom environments and setup-only pipelines with `darkhephy plan NAME`. Text and JSON show inspected dependencies, blockers and ordered preparation actions for matching operator-authorized staged payloads. Planning stays read-only.

## 0.1.18

### Added

- Use `darkhephy doctor NAME` to inspect the selected workflow's installed dependencies and inherited tool and SDK pins. Reports distinguish satisfied, missing, incompatible and undetectable requirements. Qualified Unreal Win64 recipes use read-only host detection.

## 0.1.17

### Added

- Add capability-scoped Unreal environment recipes for the seven qualified Epic Launcher Win64 builds. The adapter resolves audited prerequisite pins and can compose them with custom declarations. CLI environment execution remains gated.

## 0.1.16

### Added

- Declare and inherit custom tool and SDK version requirements in format-1 definitions. Pipelines can select an environment and begin with a bare `setup` operation. `check` validates the declarations offline. `plan` and `run` report an error for pipelines that select a custom environment or request setup.

## 0.1.15

### Added

- Add a standalone C++ Environment library that resolves recipe inheritance and composition in memory. It intersects numeric version constraints, supports compatible overrides, and reports conflicting declarations and broken recipe references. The CLI does not yet expose this library.

## 0.1.14

### Changed

- Document the current Unreal packaging and directory-store workflow with a copyable selected-scene QA pipeline, store permissions, verification and retry guidance. Clarify the exact-build and mounted test evidence and which CI reports belong to the v1 design.

## 0.1.13

### Added

- Extend opt-in Windows QA store qualification with an interrupted copy, orphan recovery and separate publisher processes contending for the same drop. The mounted cases require an operator-authorized remote destination.

## 0.1.12

### Added

- Select scenes, verify the default boot map and publish strictly verified Win64 Development legacy Pak stages on the exact Epic Launcher builds listed in the Unreal qualification matrix, from UE 5.3.2 through 5.9.0 Preview 2. Package reports identify the matched engine build.

## 0.1.11

### Fixed

- `plan` and `run` authorize and resolve only the artifact stores referenced by the selected workflow. `doctor` can inspect the Unreal project and tools without publication grants.

## 0.1.10

### Added

- Publish strictly verified Unreal development packages to a directory artifact store. Preview the destination and package dependency with `plan`, and use an operator profile to authorize a mounted QA destination. Drops include a content-keyed receipt with byte counts and SHA-256 digests.

## 0.1.9

### Added

- Select scenes and verify a staged boot map on the qualified Unreal 5.8.4 Launcher build for Win64 Development legacy Pak. Strict runs compare the Pak contents against the uncooked dependency closure and independently observed engine startup content. Each selected package records package provenance, discrepancies and staged-file SHA-256 digests.
- The opt-in Unreal CLI qualification exercises clean packages, an injected map and repeated cooks. It records per-file digest changes even when the package inventory matches.

## 0.1.8

### Added

- An opt-in Unreal Win64 fixture generates maps on the selected engine, records the uncooked dependency graph, inventories staged Pak files, and checks default-map startup. The qualification matrix records results and rerun instructions for each target build.

## 0.1.7

### Added

- Define engine scene aliases and set `scenes`, `boot` and `strict` independently for each package step. `darkhephy check` validates the selections offline and reports invalid references at their source locations.
- Planning resolves logical scene names to adapter asset IDs and reports missing package capabilities before a run starts. Unreal continues to use project settings for bare packages. Explicit scene selection, boot overrides and strict packaging require adapter support.

## 0.1.6

### Added

- `darkhephy plan NAME --json` previews the engine provider, host target, ordered operations and required capabilities without an engine installation.

### Changed

- Workflow previews and runs share the same resolved plan. A run checks every step's required capabilities before starting any engine operation.

## 0.1.5

### Changed

- The CLI uses typed commands and flags with shared definitions for option validation and help. Existing invocations, output, and exit codes are preserved.

### Added

- CLI tests cover command and option diagnostics, help and version output, and project, definition, engine, and output paths with spaces.

## 0.1.4

### Added

- Contributors can run the same formatting check as CI for C++, Python, Bash and PowerShell, including scripts embedded in GitHub Actions workflows. The check enforces separation after completed control blocks and between functions.

## 0.1.3

### Added

- Contributors can check their version's changelog entry locally and in pull requests.

### Changed

- GitHub Releases use the reviewed changelog entry for each minor or patch version. Major release notes collect the entries since the previous published major release.

## 0.1.2

[Published release and downloads](https://github.com/ocarizr/dark-hephy/releases/tag/v0.1.2)

### Changed

- Each squash commit on `main` now triggers a tested release. Windows, Linux and macOS archives include the applicable license and credits, with SHA-256 checksums for verification. Contributors must increase the numeric version for every PR, including documentation changes. [Release workflow commit](https://github.com/ocarizr/dark-hephy/commit/5bce4b296f3a84938d886c1ac2dc06819c3e4524)

## 0.1.1

Source history from [PR #1](https://github.com/ocarizr/dark-hephy/pull/1). This version had no published GitHub Release.

### Added

- Dark Hephy's custom license permits royalty-free private and commercial use. Products and services that use Dark Hephy and are public or commercial must display the credit from the version they use, including when the tool runs only in their build pipeline. [License and product credit](https://github.com/ocarizr/dark-hephy/blob/2ee1fc18c8b6aa717d9b5b4c9a385794c2b9416a/LICENSE)
- Before numbered releases, the [design and native build scaffold](https://github.com/ocarizr/dark-hephy/commit/e1d32eae5d76d2eb39e243704c8ed8513374850f) established the project. The [0.1.0-dev implementation](https://github.com/ocarizr/dark-hephy/commit/de1c261a9a26410b3af435d9759ae84a4b13f819) added local Unreal editor builds, asset validation, smoke tests and development packaging.
