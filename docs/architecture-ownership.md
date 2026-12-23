# Architecture ownership and dependencies

Use the [engineering constitution](engineering-constitution.md) to review extractions. This page records the 0.6.0 baseline and the intended 0.7.0 graph. Owner names below are review roles assigned per PR. An owner approves changes to the domain's exported contracts and evidence. The engineering maintainer owns the graph and its checks.

## Observed in 0.6.0

| Evidence | Current gap and handoff |
| --- | --- |
| [Solution](../DarkHephy.sln), [CLI references](../build/darkhephy.vcxproj) and [Unix driver](../build/native.proj) | The CLI references production libraries directly. Windows defines membership and references in projects and property sheets. The Unix driver enumerates its own source and archive sets, groups Unreal discovery and Perforce source objects into the Unreal archive, and links from `main.cpp`. ENG-03 owns shared inventory and host deltas. |
| [Language references](../build/language.vcxproj), [language header](../src/language/public/definition_binding.hpp) and former model header (`src/model.hpp`) | Language and shared declarations expose environment, provisioning, build, content and artifact concepts through broad headers. CORE-01, CORE-03 and CORE-04 own typed declarations and the syntax/binding boundary. |
| [Workflow references](../build/workflow.vcxproj), [workflow header](../src/workflow/public/planning.hpp) and former Unreal Perforce header | Workflow links build specification, environment and artifacts, and directly includes Perforce. The Perforce header in turn imports artifacts. CORE-05 and ADP-03 own the removal of provider references from planning. |
| [Unreal references](../build/unreal.vcxproj), [Unreal targets header](../src/unreal/public/targets.hpp) and [Unreal package header](../src/unreal/public/package_evidence.hpp) | Unreal uses build, environment, content and artifact services, and its headers reach into workflow and Perforce. APP-01 and ADP-04/05 own the port boundary and removal of reverse dependencies on workflow. |
| [CLI implementation](../src/darkhephy/private/startup.cpp), [secret helper](../src/application/public/secret_access.hpp) and [Unreal process implementation](../src/unreal/private/tool_launch.cpp) | CLI owns command orchestration, platform calls and Unreal implementation access, including `unreal_detail.hpp`. Unreal owns Windows and POSIX process code. CORE-02 and APP-02/03/04 own the moves to platform, application and execution. |
| [Artifacts implementation](../src/artifacts/private/inventory.cpp), [provisioning references](../build/provisioning.vcxproj) and [inspection implementation](../src/environment/private/dependency_inspection.cpp) | Artifacts combines product and transport logic including WinHTTP. Provisioning links artifacts and environment. Inspection calls Windows APIs. CORE-02/06 and ADP-01/02 own separation of policy, platform effects and delivery. |

A project reference documents a link relationship. Includes can expose additional dependencies, even where a project does not declare an edge. An archive grouping can hide coupling that would otherwise become visible as a cycle. Check all three views when reconciling the baseline.

## CPP-08 shared result ownership

The Core owner maintains the [result header-only target](cpp-08-result-contract.md), which has
no repository dependencies. Each migrating domain owns its typed failures and diagnostic
translation at the boundary it implements. See the [CPP-08 migration handoff](cpp-08-exception-audit.md)
for explicit sites, implicit boundaries, and evidence owners.

## CORE-03 ownership

[Syntax](../src/syntax) is a static library using Models and the shared Result contract. It parses complete format 1 and
2 entries and format 2 modules from caller-provided text. Its AST owns declaration names, decoded literal
values, references, templates, and ordered children for fields, objects, arrays, and operations. It retains byte
spans and can represent unresolved references and imports without opening a path.

[Language](../src/language/private/entry_binding.cpp) projects entry AST nodes into the definition in source order. Syntax
notifies the projection at declaration, value, and closing-delimiter boundaries. This lets the existing
contextual checks report an earlier error before Syntax reads a later malformed token. Language owns
provider validation, type checks, scopes, module and input lookup, and the operator profile. The Syntax MSTest
project links Syntax and Models.

## CORE-01 ownership

[Models](../src/models/public) exports source locations, located values, diagnostic formatting and operation spellings. Its fallible helpers use the header-only Result target. Language owns the [bound definition](../src/language/public/definition.hpp) and its scene identifiers. Environment, content policy and artifact products own their recipe, policy and publication facts.

[Source evidence](../src/source_evidence/public) exports the snapshot data consumed by workflow and the Git object name accepted by the Perforce adapter. Unreal owns the qualified source build identity. Its callers supply the expected revision to Perforce, and package reporting renders the same identity using its existing spelling.

## CORE-02 ownership

The [portable contracts](../src/platform_contracts/public) cover scoped process execution, environment observation and child overrides, path encoding, executable inspection, clocks, cancellation, file I/O, lock ownership and replacement. The [host library](../src/platform_services) implements those contracts. The current CLI executable and native test entry points link the host library. The combined CLI and application translation unit still invokes portable effects for its application work until APP-02 through APP-04 split it.

Unreal, source setup, Perforce and the secret worker share an argument-vector launcher. Windows supplies an explicit inherited-handle list for redirected streams and creates the child inside a kill-on-close job. POSIX starts a separate process group, polls using a monotonic clock, signals the group on cancellation or timeout, and reaps its direct child. The host's orphan reaper owns grandchildren once their parent exits. The Windows batch command tail, private response pipe, optional protected input stream and implicit log-relative working directory preserve their caller-specific semantics. POSIX retains its inherited directory by default.

| Residual effect | Owner and reason |
| --- | --- |
| Token selection, alternate-user launch, managed installer job and boot state | Provisioning retains the token/ACL and narrowly built environment, verified payload pin, authority callback, diagnostic truncation, and restart evidence as one trust boundary. It uses platform argument quoting, clocks, executable inspection and atomic commit. |
| No-follow directory pinning, hard-link and alternate-stream validation, protected deletion | Provisioning and directory publication retain the handle-backed identity validations used by their staging and commit protocols. Their atomic rename uses the host service. |
| Range locking, replacement probes, WinHTTP and SMB authentication | Directory and HTTP publication retain their transport-specific exclusion probes, receipts, interruption recovery, request handling and impersonation. The Perforce publisher uses the platform exclusive-open lock and keeps its own revalidation and retry decisions. |
| Credential buffer clearing, impersonation and local-volume check | The secret and SMB helpers retain credential ownership through token acquisition, cleanup and grant checks. Child I/O and process supervision use the platform service. |
| Unreal registry discovery, source and SDK qualification | Unreal retains the provider-specific keys, lookup order and build evidence. Generic path conversion and child execution use platform contracts. |

## ADP-04 Unreal discovery ownership

[Unreal discovery](../src/unreal/private) locates projects and engines, reads project descriptors and literal
rules, identifies installations and source checkouts, reads stock target receipts, and evaluates exact build
variants and prerequisites. Production composition interprets workflow steps, selects source providers, and
supplies typed recipe and operation requests. Engine revision stays distinct from project revision and
observational Git cleanliness. Engine describe and probe expose capabilities, availability, identity, and variants.
CORE-06 combines Unreal and worker observations into readiness.

ADP-05 consumes the qualified target in the bound build specification, the typed probe result, and prerequisite
observations. It owns operation execution and package evidence collection. ADP-06 owns UGS. The two parsed
workflow and recipe MSTest cases retain their assertions and method names in the directory integration target,
which already links Unreal, Language, and Workflow.

## ADP-05 Unreal build and package ownership

[Unreal operations](../src/unreal/private/operations.cpp) lower from capability and prerequisite
observations and execute the bound build target through platform process services. Command builders own UBT,
UAT, and Editor arguments. Compilation collects manifests and target receipts. Ordinary packaging checks
stage and archive products. Selected packaging revalidates the supported engine fingerprint before creating
an invocation-local project. It inspects the actual Pak or IoStore stage and verifies target, scene, boot,
and content evidence before offering a strict product to publication. Execution sequences operations and
stops downstream work on failure.

DIST-02 should rerun supported Launcher and pinned source Win64 builds and packages, including Pak,
IoStore with companion Pak, selected maps, boot proof, content alert and block, and downstream publication.

## ADP-06 UGS distribution ownership

[UGS](../src/ugs/public/distribution.hpp) stages application runtime files, exports verified
Editor and application archives, checks independently pinned receipts against fresh source evidence, and
coordinates the scoped publisher and local receipt commit. Its parser proposes the legacy or modern INI
change. Application retains the exclusive output contract and identical-output replay.

The Windows composition root binds Unreal's Editor build, payload eligibility and build identity, source
inspection and application materialization, and scoped archive publication. Unreal owns BuildGraph,
GitDependencies, .NET invocation and native module and tool evidence. Perforce owns depot queries,
exact-path authorization, locking, submit and readback. Artifacts owns manifests, ZIP integrity and archive
version comparisons. [Phase D handoff](milestone-7-adp06-ugs.md)

## CORE-05 ownership

[Workflow](../src/workflow/public/planning.hpp) selects and orders steps, checks capability requirements, binds a strict
package to its consumer, and derives names and identities. Its artifact dependency uses the
[product contract](../src/artifacts/public/models/products.hpp). Package naming uses the engine's descriptor
for display labels and stock target rules. Engine Contracts carry an optional, owning project
[snapshot](../src/source_evidence/public/snapshot.hpp) alongside the independent revision and naming context.
Workflow binds the observation and leaves reinspection to the adapter. The Artifacts
[Editor source stamp](../src/artifacts/public/models/products.hpp) owns either planned changelists or the
complete Source observation. Workflow and CLI read the changelists from either form. Unreal and UGS
require the full observation before build, resume, or export effects.

The [publication authorization bridge](../src/application/public/publication_policy.hpp) supplies archive eligibility, destination rules,
and credential requirements. It retains authorization, target discovery, project and editor source
inspection, and environment and preparation observations. Workflow applies those observations to
the selected steps and reports readiness. Execution still revalidates provider observations before
using them in receipts or running dependent work.

The native planner contracts exercise synthetic descriptors without linking Unreal into the Workflow
test DLL. The existing UGS and HTTP binding cases run through the production policy from the
artifact integration DLL. ENG-04 uses the same reviewed captures, including command output, diagnostic
locations and receipt shapes.

## ADP-01 artifact ownership

The Artifacts static library owns the [verified product](../src/artifacts/public/verified_product.hpp),
[verified archive](../src/artifacts/public/verified_archive.hpp), and
[publication port](../src/artifacts/public/publication_provider.hpp).
Build specification, content qualification, and source observations enter through the typed manifest.
Artifacts owns inventory and manifest policy, canonical receipt bytes, and ZIP and ZIP64 record layout.
The ZIP reader checks records and entry bytes against the manifest inventory using pinned handles.
File evidence counts and hashes streamed bytes, including during a verified copy.

Application authorizes publication during check, plan, and run. Workflow binds the product and expected build
identity to the publish step. Execution dispatches that step to the
[production publication bridge](../src/darkhephy/private/production/workflow_run_publication.cpp).
The bridge revalidates grants, accesses secrets, and checks destinations. Artifact publication checks the product,
planned identity, and qualification evidence before calling the selected provider. Directory archive replay checks
the receipt, entry names, manifest, and archive evidence through readback callbacks before the provider can advance
latest or clean up a moved export. UGS uses the scoped verified Editor archive and changelist policy.

## ADP-02 storage adapter ownership

The [Directory/SMB](../build/directory.vcxproj) and [HTTP](../build/http.vcxproj) libraries implement the publication
port. [Production startup](../src/darkhephy/private/startup.cpp) constructs the adapters. The production publication
bridge supplies the validated destination or HTTP settings and scoped bearer callback after it revalidates
authorization.

Directory/SMB owns immutable commits, locking and interruption recovery, optional latest promotion, and ZIP
source cleanup after verified success. HTTP owns WinHTTP requests, wire encoding, digest and byte-count confirmation,
retry, and local markers. Both reuse Artifact receipt and byte-readback contracts. Platform provides shared Windows
handle operations. Each adapter has a Windows implementation, an unsupported-host implementation, and its own
Windows MSTest suite. See the [DIST-02 handoff](artifact-publication-acceptance.md#adp-02-requalification-for-dist-02).

## ADP-03 source control ownership

[Source evidence](../src/source_evidence/public/query.hpp) owns typed
project, engine and UGS queries and observations. Workflow binds revisions and typed source evidence. The
CLI composition root selects the project and engine providers and supplies the scoped UGS ports.
Unreal owns the pinned engine identity and calls the injected queries when discovery or execution needs
to observe source. Git and Perforce each build as a static library with a native test DLL. Git owns
checkout discovery and the workspace probe. Perforce owns have-set qualification, pinned import
attestation and approved UGS archive operations through Artifact product contracts.

See the [Git wire contract](git-source.md) and [Perforce qualification handoff](perforce-source.md#adp-03-requalification-for-dist-02).

## CORE-06 ownership

[Environment](../src/environment/public/requirements_and_recipes.hpp) resolves the selected recipe and evaluates ordered worker and engine
observations into typed readiness. The engine adapter supplies recipe and requirement observations. The
CORE-05 plan interprets those facts alongside setup intent and the results of read-only preparation
previews. The inspector does not load grants or dispatch setup.

[Provisioning](../src/provisioning/public/preparation.hpp) owns preview, per-action grant reload, ordered preparation,
and child-only activation after verification. The machine handoff rejects newly missing requirements
before installation, shares successful launches for identical installer payloads, and requires a fresh
verification spanning the planned machine requirements before recovery can complete. Windows owns
the token checks, payload pinning, installer process and durable boot journal. Portable handoff rules
consume observations and report typed installer outcomes back to CLI rendering.

## APP-02 ownership

[Application](../src/application/public/workflow_use_cases.hpp) owns the entry points for init, check, doctor, plan, run and
UGS config. It binds definitions through Language and resolves selected workflows through Workflow.
Typed reports carry check results, project and source observations, workflow plans and readiness
outcomes. Workflow entry points receive adapter descriptors, observation callbacks and publication
authorization through ports. Init and UGS config share an exclusive-write result contract, and
UGS config delegates syntax changes to the distribution library.

The [native command bridge](../src/darkhephy/private/production/commands.cpp) binds the production ports to observations and
runtime adapters selected by [startup](../src/darkhephy/private/startup.cpp). It retains engine
lifecycle facts for existing rendering. The execution boundary
distinguishes independent archive workflows, managed setup and ordinary execution. Application tests substitute fakes at these boundaries.

## APP-03 ownership

[Execution](../src/execution/public/step_execution.hpp) verifies the resolved
environment and runs effects in plan order, with cancellation checkpoints before dispatch and
between lowered engine actions. It records the attempted step index, operation and typed result in
the current run. The engine adapter lowers and interprets native results. Execution checks that
collected evidence matches the completion from the current work and belongs to its output.
A failed or cancelled step stops dispatch. Publication and editor bundling require the producer
bound by Workflow to have completed, and the production effects verify the concrete product
before export or publication. The offline Execution MSTest project links no Unreal adapter.
The legacy Workflow integration suite also exercises the new execution entry point.

## APP-04 ownership

[CLI](../src/cli) translates the six public commands into typed application requests and renders
their results. The [command port](../src/application/public/command_ports.hpp) carries displayable observations
without transporting authorization grants. The CLI test library substitutes the command port and
uses the same parser, presenters and exit mappings as the executable.

[Startup](../src/darkhephy/private/startup.cpp) wires the engine and publication provider factories and adapts platform
arguments and output. The [native command bridge](../src/darkhephy/private/production/commands.cpp) supplies the
APP-02 use cases with the same ordered observations and authorization checks. The
[workflow runtime](../src/darkhephy/private/production/workflow_run.cpp) initializes and verifies the run and hands off
to APP-03 execution. The native bridge still uses the Unreal discovery and UGS interfaces and the existing operator and
transport helpers. ADP-01 through ADP-06 own their adapter boundaries.

## Target matrix

An arrow goes from the consumer to its direct dependency. Each row lists the allowed internal dependencies exhaustively, including link-only edges. An owner may export contracts separately from implementation with the same ownership. A dependency marked “contracts” grants only that surface. Self-dependencies within a library are implicit. Standard library and approved external dependencies are outside this internal matrix and subject to the platform and visibility rules below.

| Domain or adapter and review owner | Owns and exports | Primary 0.6.0 sources | Allowed direct dependencies |
| --- | --- | --- | --- |
| Models and facts · Core model owner | Stable identifiers, scoped enums, typed facts, diagnostics and shared result primitives | `model.hpp`, `host_target.hpp` | None |
| Platform contracts · Platform owner | Portable paths, files, storage I/O, process groups, child environments, clocks, locking, atomic writes and secure handles | `paths.hpp`, primitives in CLI, Unreal, provisioning and artifacts | Models and facts |
| Platform services · Platform owner | Host implementations of platform contracts, including OS capabilities and native transports' low-level I/O | OS branches in `main.cpp`, `unreal.cpp`, `dependency_inspection.cpp`, Windows sources and transport primitives | Platform contracts, Models and facts |
| Build specification · Build owner | Typed targets, roles, configuration, platform, architecture and build requests | `build.*`, `host_target.hpp` | Models and facts |
| Environment · Environment owner | Requirements, recipes, observed readiness facts and portable inspection/validation | `environment.*`, portable parts of `dependency_inspection.*` | Models and facts, Build specification, Platform contracts |
| Provisioning · Provisioning owner | Authorized setup use cases, grants, activation and continuation | `provisioning*.*`, managed preparation in CLI | Models and facts, Environment, Platform contracts, Artifact products |
| Content policy · Content owner | Catalog criteria, exceptions, findings and dispositions | `content_policy.*` | Models and facts |
| Artifact products · Artifact owner | Product identity, naming, inventory, ZIP verification, receipts, transport publication ports and the scoped archive publication port used by UGS | `artifacts.*`, `artifact_options.hpp` | Models and facts, Build specification, Content policy, Source evidence, Platform contracts |
| Source evidence · Source owner | Revision, snapshot, cleanliness and typed query ports | Source fields in build context, Git in CLI, `perforce_source.hpp` | Models and facts |
| Engine contracts · Engine contract owner | Capability-scoped describe, probe, lower and collect ports and operation evidence | Operation and result types in workflow and Unreal | Models and facts, Build specification, Environment contracts, Content policy contracts, Artifact products contracts, Source evidence |
| Syntax · Language owner | Text, tokens, AST, grammar and format parsing | Entry and module ASTs, grammar and source spans in `src/syntax/` | Models and facts |
| Language · Language owner | Binding, module/scope and input rules, operator profile validation, diagnostics and typed definitions | `language.cpp`, `language_*`, `definition.hpp` | Syntax, Models and facts, Build specification, Environment contracts, Provisioning contracts, Content policy contracts, Artifact products contracts, Source evidence, Engine contracts, Platform contracts |
| Workflow · Workflow owner | Deterministic step selection, ordering, plan and readiness interpretation | `workflow.*`, planning in CLI | Language, Models and facts, Build specification, Environment contracts, Provisioning contracts, Content policy contracts, Artifact products contracts, Source evidence, Engine contracts |
| Execution · Execution owner | Effect sequencing, cancellation, step outcomes and collection coordination | Execution loop in CLI and process/result coordination in Unreal | Workflow, Models and facts, Engine contracts, Environment contracts, Provisioning contracts, Artifact products contracts, Platform contracts |
| Application · Application owner | Command use cases, inputs, dependency orchestration and reporting model | Use cases and helpers in `main.cpp`, `cli_publication.hpp`, `cli_secret.hpp` | Models and facts, Language, Workflow, Execution, Build specification, Environment, Provisioning, Content policy, Artifact products, Source evidence, Engine contracts, Platform contracts |
| CLI · CLI owner | Argument parsing, rendering, exit codes | CLI entry and presentation in `main.cpp` | Application, Models and facts |
| Unreal · Unreal owner | UE discovery, target metadata, UBT/UAT/editor arguments, UE inspection, native package and test evidence | `unreal*.*` except UGS publication | Engine contracts, Models and facts, Build specification, Environment contracts, Content policy, Artifact products, Source evidence, Platform contracts |
| Git · Source owner | Git revision and clean, dirty or unknown observations | Git process calls and result handling in CLI | Source evidence, Models and facts, Platform contracts |
| Perforce · Source owner | P4 revision and snapshot probes and scoped archive/depot effects for UGS | `perforce_source.*`, provider-specific portions of publication and source setup | Source evidence, Models and facts, Artifact products contracts, Platform contracts |
| UGS · Distribution owner | Editor bundle assembly and publication, configuration, application updates and verified reuse | `unreal_editor_bundle_windows.cpp`, UGS logic in Perforce, Unreal and CLI | Engine contracts, Models and facts, Build specification, Artifact products, Source evidence, Platform contracts |
| Directory/SMB · Storage owner | Local and SMB publication and observation, copy/move and conflict behavior | `directory`, `directory_test` | Artifact products contracts, Models and facts, Platform contracts |
| HTTP · Storage owner | HTTP publication mapping, request/confirmation and replay policy | `http`, `http_test` | Artifact products contracts, Models and facts, Platform contracts |
| Test-only synthetic engine · QA owner | Synthetic project and target interpretation, deterministic operations and typed conformance evidence | [QA-02 native test project](milestone-7-qa02-conformance.md#build-and-isolation) | Engine contracts, Models and facts, Build specification, Environment contracts, Artifact products contracts |
| Production composition root · Application owner | Concrete provider selection, construction and startup wiring | Construction and selection in `main.cpp` | CLI, Application, Provisioning, Artifact products, Engine contracts, Source evidence, Platform services, Unreal, Git, Perforce, UGS, Directory/SMB, HTTP |

Adapter collaboration passes through owning ports and injected implementations. For example UGS consumes an engine bundle capability and scoped archive publication port. Unreal produces verified product inputs and delegates source queries to the source port. Workflow orders a publication step without importing a transport. The composition root wires these implementations. Tests may wire fakes in their own test-only roots. Native test projects typically depend on the subject and its public dependencies. A domain's unit tests may privately include that domain's implementation headers. Integration tests use public entry points and explicit fixture libraries.

## QA-03 ownership review

The publication policy integration cases link the public composition seams through the
existing directory integration target. The Workflow unit cases select a caller-supplied
descriptor without importing Unreal. The Unreal adapter owns source registry and CookList
interpretation in [source package expectations](../src/unreal/private/source_package_expectations.cpp), and validates the staged Pak and IoStore
listings in [staged package listings](../src/unreal/private/staged_package_listings.cpp).

Application exposes the environment recipe projection used by composition. The Environment
and Content Policy owners publish separate portable contract archives for recipe/version
resolution and policy normalization. Language and Workflow use those archives, and the Unreal
adapter uses the Environment contract archive. Runtime inspection and content scoring stay in
the corresponding implementation archives.

Platform Services owns generic Windows registry, PE, execution host and session-lock effects.
The Provisioning owner retains the managed install trust boundary, including the authority
journal, protected input validation, installer job and token constraints. The Windows-only
implementation and disposable fixture units are named in the matrix and checked against the
private owning project and host inventory. Shared provisioning decisions consume portable
types. The [QA-03 evidence](milestone-7-qa03-quality.md#debt-review) records the zero-debt
gate and pending hosted and owner sign-off.

## Public surface and enforcement

Exported headers use the physical owner and the path under its public directory, such as
`<models/version.hpp>` for `src/models/public/version.hpp`. The
[Phase F conventions and staged inventory](naming-and-includes.md) record the migration.
Private sources and headers use `src/<project>/private/`. Native tests and fixtures use
`tests/<project>/private/`. Shared test support uses `tests/<project>/support/` with a logical
include and explicitly authorized test consumers. The
[native include settings](native-development.md#shared-msbuild-inventory) define target-scoped
public views and register test support and white-box access. Keep construction headers
public at adapter boundaries for composition. Bind schemas through public contracts and make stable
DTOs explicit. Keep platform macros, headers, native handles and process APIs in platform implementations.
Place provider semantics in the adapter and use injected portable platform contracts for native effects.

- Reject dependencies absent from the matrix, including transitive-include reliance, sibling private headers, relative path escapes and concrete adapter types in core or application. Reject cycles in the cross-domain include and build/link graphs. Inspect exported headers for leaked includes and OS types, including conditional includes.
- ENG-02 owns automated architecture checking and the temporary violation register. ENG-03 owns graph and archive parity. Domain owners remove listed violations in their roadmap tasks. The engineering maintainer checks the matrix and validates the reusable check against deliberate negative fixtures before making it required.
- Keep any temporary migration edge in the baseline with its source and destination, reason, owner, approved review and removal task. Check changes against that inventory and require zero outstanding exceptions at release. [Acceptance scorecard](milestone-7-engineering.md#acceptance-scorecard)
