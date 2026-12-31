# M7-QUAL-01 advisory inventory

Candidate ` aaecd8f7a9eb4015973c722de0ca458fc20907d2 `, tree ` 67382ffa0b035bd3babab755490c250a947dce37 `.
Every preferred-limit advisory from the committed release engineering run is listed below. See the [review record](milestone-7-phase-f-owner-review.md#preferred-limits-and-repeated-policy) for technical dispositions and open owner decisions. The [0.6.34 inventory](https://github.com/ocarizr/dark-hephy/blob/53c759df19547078f3099900024f5e37cb273c69/docs/milestone-7-phase-f-advisories.md) is retained as historical evidence.

Native routing follows the [architecture matrix](architecture-ownership.md#target-matrix) and [test subject map](../python/engineering/ownership_matrix.json). QA covers cross-system pytest and the synthetic engine, with domain review for the behavior under test. Build covers build checks and CI examples. Engineering covers policy and format tooling. Release covers release tooling and checks. Provisioning owns its Python helper. The worker runner is routed with application composition.

| Review route | Advisories | Files | File lines | Callable lines | Complexity | Nesting |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [Application and composition](#application-and-composition) | 82 | 19 | 10 | 48 | 24 | 0 |
| [Artifact products](#artifact-products) | 58 | 17 | 3 | 31 | 23 | 1 |
| [Build](#build) | 40 | 13 | 6 | 17 | 15 | 2 |
| [CLI](#cli) | 38 | 6 | 3 | 25 | 10 | 0 |
| [Content policy](#content-policy) | 2 | 1 | 0 | 1 | 1 | 0 |
| [Core models and Result](#core-models-and-result) | 7 | 1 | 1 | 3 | 2 | 1 |
| [Engine contracts](#engine-contracts) | 1 | 1 | 0 | 0 | 1 | 0 |
| [Engineering tooling](#engineering-tooling) | 45 | 15 | 5 | 8 | 26 | 6 |
| [Environment](#environment) | 5 | 2 | 1 | 4 | 0 | 0 |
| [Execution](#execution) | 6 | 1 | 1 | 3 | 2 | 0 |
| [Language and syntax](#language-and-syntax) | 128 | 25 | 12 | 65 | 49 | 2 |
| [Platform](#platform) | 19 | 7 | 4 | 9 | 6 | 0 |
| [Provisioning](#provisioning) | 90 | 18 | 12 | 52 | 24 | 2 |
| [QA](#qa) | 149 | 47 | 17 | 112 | 15 | 5 |
| [Release](#release) | 8 | 5 | 1 | 4 | 2 | 1 |
| [Source](#source) | 92 | 17 | 11 | 50 | 31 | 0 |
| [Storage](#storage) | 55 | 12 | 6 | 35 | 13 | 1 |
| [UGS distribution](#ugs-distribution) | 38 | 7 | 5 | 22 | 10 | 1 |
| [Unreal](#unreal) | 243 | 42 | 30 | 130 | 80 | 3 |
| [Workflow](#workflow) | 38 | 10 | 5 | 21 | 12 | 0 |
| **Total** | **1144** | **266** | **133** | **640** | **346** | **25** |

## Application and composition

### [python/worker/secret_worker.py](../python/worker/secret_worker.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [144](../python/worker/secret_worker.py#L144) | ` smb_credential_response ` | complexity | 13 | 10 |

### [src/application/private/definition_files.cpp](../src/application/private/definition_files.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [31](../src/application/private/definition_files.cpp#L31) | ` dh::application::init(InitRequest, InitFiles) ` | complexity | 13 | 10 |
| [31](../src/application/private/definition_files.cpp#L31) | ` dh::application::init(InitRequest, InitFiles) ` | function-lines | 70 | 40 |
| [127](../src/application/private/definition_files.cpp#L127) | ` dh::application::ugs_config(UgsConfigRequest, UgsConfigPorts) ` | function-lines | 51 | 40 |

### [src/application/private/workflow_use_cases.cpp](../src/application/private/workflow_use_cases.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/application/private/workflow_use_cases.cpp#L1) | ` file ` | file-lines | 303 | 300 |
| [245](../src/application/private/workflow_use_cases.cpp#L245) | ` dh::application::run(WorkflowRequest, bool, WorkflowPorts, ExecutionPort) ` | complexity | 11 | 10 |
| [245](../src/application/private/workflow_use_cases.cpp#L245) | ` dh::application::run(WorkflowRequest, bool, WorkflowPorts, ExecutionPort) ` | function-lines | 53 | 40 |

### [src/application/public/publication_metadata.hpp](../src/application/public/publication_metadata.hpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [11](../src/application/public/publication_metadata.hpp#L11) | ` dh::production::http_public_value(VariableValue) ` | function-lines | 49 | 40 |
| [14](../src/application/public/publication_metadata.hpp#L14) | ` dh::production::http_public_value::(const T &value) -> Result<std::string> ` | function-lines | 44 | 40 |

### [src/application/public/publication_planning.hpp](../src/application/public/publication_planning.hpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [53](../src/application/public/publication_planning.hpp#L53) | ` dh::production::planning::select_editor_bundle(Definition, std::span<const Step>, size_t, HostTarget) ` | complexity | 14 | 10 |
| [53](../src/application/public/publication_planning.hpp#L53) | ` dh::production::planning::select_editor_bundle(Definition, std::span<const Step>, size_t, HostTarget) ` | function-lines | 54 | 40 |
| [108](../src/application/public/publication_planning.hpp#L108) | ` dh::production::planning::bind_archive(Definition, std::span<const Step>, size_t, HostTarget, std::string) ` | complexity | 13 | 10 |
| [108](../src/application/public/publication_planning.hpp#L108) | ` dh::production::planning::bind_archive(Definition, std::span<const Step>, size_t, HostTarget, std::string) ` | function-lines | 54 | 40 |

### [src/application/public/publication_policy.hpp](../src/application/public/publication_policy.hpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/application/public/publication_policy.hpp#L1) | ` file ` | file-lines | 521 | 300 |
| [169](../src/application/public/publication_policy.hpp#L169) | ` dh::production::PublicationAuthorization::authorize_secret(std::string_view, std::string, std::string_view, std::string, std::string) ` | complexity | 13 | 10 |
| [169](../src/application/public/publication_policy.hpp#L169) | ` dh::production::PublicationAuthorization::authorize_secret(std::string_view, std::string, std::string_view, std::string, std::string) ` | function-lines | 45 | 40 |
| [215](../src/application/public/publication_policy.hpp#L215) | ` dh::production::PublicationAuthorization::verify_receipt_root(HttpGrant) ` | function-lines | 48 | 40 |
| [275](../src/application/public/publication_policy.hpp#L275) | ` dh::production::PublicationAuthorization::authorize_http(StoreResource, std::string) ` | complexity | 14 | 10 |
| [275](../src/application/public/publication_policy.hpp#L275) | ` dh::production::PublicationAuthorization::authorize_http(StoreResource, std::string) ` | function-lines | 46 | 40 |
| [322](../src/application/public/publication_policy.hpp#L322) | ` dh::production::PublicationAuthorization::authorize_smb(StoreResource, std::string, fs::path) ` | complexity | 12 | 10 |
| [322](../src/application/public/publication_policy.hpp#L322) | ` dh::production::PublicationAuthorization::authorize_smb(StoreResource, std::string, fs::path) ` | function-lines | 41 | 40 |
| [364](../src/application/public/publication_policy.hpp#L364) | ` dh::production::PublicationAuthorization::resolve_directory(StoreResource, std::string, fs::path, Destinations) ` | complexity | 12 | 10 |
| [364](../src/application/public/publication_policy.hpp#L364) | ` dh::production::PublicationAuthorization::resolve_directory(StoreResource, std::string, fs::path, Destinations) ` | function-lines | 52 | 40 |
| [437](../src/application/public/publication_policy.hpp#L437) | ` dh::production::PublicationAuthorization::authorize_directory(StoreResource, std::string, Destinations) ` | complexity | 11 | 10 |
| [437](../src/application/public/publication_policy.hpp#L437) | ` dh::production::PublicationAuthorization::authorize_directory(StoreResource, std::string, Destinations) ` | function-lines | 44 | 40 |

### [src/application/public/secret_access.hpp](../src/application/public/secret_access.hpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/application/public/secret_access.hpp#L1) | ` file ` | file-lines | 434 | 300 |
| [210](../src/application/public/secret_access.hpp#L210) | ` dh::production::secret_invocation(OperatorProfile, fs::path, std::string_view, size_t, SecretBinding) ` | complexity | 13 | 10 |
| [210](../src/application/public/secret_access.hpp#L210) | ` dh::production::secret_invocation(OperatorProfile, fs::path, std::string_view, size_t, SecretBinding) ` | function-lines | 47 | 40 |
| [271](../src/application/public/secret_access.hpp#L271) | ` dh::production::consume_secret(OperatorProfile, fs::path, std::string_view, size_t, SecretBinding, platform::ProcessContext) ` | complexity | 12 | 10 |
| [271](../src/application/public/secret_access.hpp#L271) | ` dh::production::consume_secret(OperatorProfile, fs::path, std::string_view, size_t, SecretBinding, platform::ProcessContext) ` | function-lines | 70 | 40 |
| [358](../src/application/public/secret_access.hpp#L358) | ` dh::production::private_credential(SecretInvocation, SecretProvider, std::string_view, PrivateCredentialResponse, platform::ProcessContext) ` | function-lines | 47 | 40 |

### [src/darkhephy/private/production/commands.cpp](../src/darkhephy/private/production/commands.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/darkhephy/private/production/commands.cpp#L1) | ` file ` | file-lines | 474 | 300 |
| [127](../src/darkhephy/private/production/commands.cpp#L127) | ` dh::production::namespace_definition::CommandServices::inspect_project(Definition) ` | function-lines | 48 | 40 |
| [428](../src/darkhephy/private/production/commands.cpp#L428) | ` dh::production::commands(std::span<const EngineAdapter>, Providers) ` | function-lines | 46 | 40 |

### [src/darkhephy/private/production/environment_run.cpp](../src/darkhephy/private/production/environment_run.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/darkhephy/private/production/environment_run.cpp#L1) | ` file ` | file-lines | 423 | 300 |
| [64](../src/darkhephy/private/production/environment_run.cpp#L64) | ` dh::production::namespace_definition::write_preparation(std::ostream, EnvironmentRunReport) ` | function-lines | 48 | 40 |
| [261](../src/darkhephy/private/production/environment_run.cpp#L261) | ` dh::production::WorkflowRun::prepare_source(EnvironmentPlan, EnvironmentRunReport) ` | function-lines | 60 | 40 |
| [322](../src/darkhephy/private/production/environment_run.cpp#L322) | ` dh::production::WorkflowRun::verify_worker_environment(EnvironmentPlan, EnvironmentRunReport) ` | complexity | 15 | 10 |
| [322](../src/darkhephy/private/production/environment_run.cpp#L322) | ` dh::production::WorkflowRun::verify_worker_environment(EnvironmentPlan, EnvironmentRunReport) ` | function-lines | 81 | 40 |

### [src/darkhephy/private/production/managed_setup.cpp](../src/darkhephy/private/production/managed_setup.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/darkhephy/private/production/managed_setup.cpp#L1) | ` file ` | file-lines | 323 | 300 |
| [100](../src/darkhephy/private/production/managed_setup.cpp#L100) | ` dh::production::namespace_definition::standard_worker_setup(WorkflowOptions, EnvironmentPlan, std::function<Result<std::vector<DependencyInspection>>()>) ` | function-lines | 50 | 40 |
| [209](../src/darkhephy/private/production/managed_setup.cpp#L209) | ` dh::production::namespace_definition::install_machine_requirements(WorkflowOptions, ResolvedPlan, provisioning::MachineHandoff, Outcome) ` | function-lines | 48 | 40 |
| [259](../src/darkhephy/private/production/managed_setup.cpp#L259) | ` dh::production::run_machine_setup(WorkflowOptions, Definition, ResolvedPlan, OperatorProfile, UnrealEngineLifecycle) ` | function-lines | 64 | 40 |

### [src/darkhephy/private/production/publication_run.hpp](../src/darkhephy/private/production/publication_run.hpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [12](../src/darkhephy/private/production/publication_run.hpp#L12) | ` dh::production::publication_directory(fs::path, std::string, std::string_view, Destinations, PublicationPaths, std::function<Result<void>(const fs::path &)>) ` | complexity | 12 | 10 |
| [12](../src/darkhephy/private/production/publication_run.hpp#L12) | ` dh::production::publication_directory(fs::path, std::string, std::string_view, Destinations, PublicationPaths, std::function<Result<void>(const fs::path &)>) ` | function-lines | 73 | 40 |

### [src/darkhephy/private/production/ugs_run_windows.cpp](../src/darkhephy/private/production/ugs_run_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [64](../src/darkhephy/private/production/ugs_run_windows.cpp#L64) | ` dh::production::namespace_definition::ugs_output(WorkflowOptions, fs::path) ` | function-lines | 45 | 40 |
| [174](../src/darkhephy/private/production/ugs_run_windows.cpp#L174) | ` dh::production::run_ugs_application(WorkflowOptions, ResolvedPlan) ` | function-lines | 56 | 40 |

### [src/darkhephy/private/production/unreal_observation.cpp](../src/darkhephy/private/production/unreal_observation.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/darkhephy/private/production/unreal_observation.cpp#L1) | ` file ` | file-lines | 417 | 300 |
| [106](../src/darkhephy/private/production/unreal_observation.cpp#L106) | ` dh::production::source_operation_blocker(UnrealEngineLifecycle, std::span<const ResolvedStep>) ` | function-lines | 42 | 40 |
| [151](../src/darkhephy/private/production/unreal_observation.cpp#L151) | ` dh::production::namespace_definition::locate_unreal_tools(WorkflowOptions, HostTarget, std::span<const ResolvedStep>, fs::path) ` | function-lines | 43 | 40 |
| [268](../src/darkhephy/private/production/unreal_observation.cpp#L268) | ` dh::production::inspect_workflow_environment(WorkflowOptions, Definition, WorkflowEnvironment, bool, bool, UnrealEngineLifecycle, std::span<const EngineSetupAction>) ` | function-lines | 96 | 40 |

### [src/darkhephy/private/production/workflow_observations.cpp](../src/darkhephy/private/production/workflow_observations.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/darkhephy/private/production/workflow_observations.cpp#L1) | ` file ` | file-lines | 504 | 300 |
| [337](../src/darkhephy/private/production/workflow_observations.cpp#L337) | ` dh::production::namespace_definition::UnrealWorkflowObservations::inspect_worker_environment(WorkflowEnvironment, bool, bool, bool) ` | complexity | 11 | 10 |
| [367](../src/darkhephy/private/production/workflow_observations.cpp#L367) | ` dh::production::namespace_definition::UnrealWorkflowObservations::package_naming(ResolvedBuild, std::span<const ContextInterpolation>) ` | complexity | 12 | 10 |
| [367](../src/darkhephy/private/production/workflow_observations.cpp#L367) | ` dh::production::namespace_definition::UnrealWorkflowObservations::package_naming(ResolvedBuild, std::span<const ContextInterpolation>) ` | function-lines | 56 | 40 |

### [src/darkhephy/private/production/workflow_run.cpp](../src/darkhephy/private/production/workflow_run.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/darkhephy/private/production/workflow_run.cpp#L1) | ` file ` | file-lines | 466 | 300 |
| [26](../src/darkhephy/private/production/workflow_run.cpp#L26) | ` dh::production::WorkflowRun::locate_engine() ` | function-lines | 56 | 40 |
| [120](../src/darkhephy/private/production/workflow_run.cpp#L120) | ` dh::production::WorkflowRun::select_output() ` | complexity | 14 | 10 |
| [120](../src/darkhephy/private/production/workflow_run.cpp#L120) | ` dh::production::WorkflowRun::select_output() ` | function-lines | 71 | 40 |
| [222](../src/darkhephy/private/production/workflow_run.cpp#L222) | ` dh::production::WorkflowRun::validate_directory_store(fs::path, fs::path) ` | function-lines | 45 | 40 |
| [268](../src/darkhephy/private/production/workflow_run.cpp#L268) | ` dh::production::WorkflowRun::prepare_output() ` | function-lines | 49 | 40 |
| [372](../src/darkhephy/private/production/workflow_run.cpp#L372) | ` dh::production::WorkflowRun::execute() ` | function-lines | 52 | 40 |
| [425](../src/darkhephy/private/production/workflow_run.cpp#L425) | ` dh::production::run(WorkflowOptions, Definition, ResolvedPlan, Destinations, OperatorProfile, UnrealEngineLifecycle) ` | function-lines | 41 | 40 |

### [src/darkhephy/private/production/workflow_run_editor_windows.cpp](../src/darkhephy/private/production/workflow_run_editor_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [41](../src/darkhephy/private/production/workflow_run_editor_windows.cpp#L41) | ` dh::production::WorkflowRun::perform_editor(execution::Step) ` | complexity | 13 | 10 |
| [41](../src/darkhephy/private/production/workflow_run_editor_windows.cpp#L41) | ` dh::production::WorkflowRun::perform_editor(execution::Step) ` | function-lines | 90 | 40 |
| [132](../src/darkhephy/private/production/workflow_run_editor_windows.cpp#L132) | ` dh::production::WorkflowRun::perform_editor_build(execution::Step) ` | function-lines | 51 | 40 |

### [src/darkhephy/private/production/workflow_run_engine.cpp](../src/darkhephy/private/production/workflow_run_engine.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [52](../src/darkhephy/private/production/workflow_run_engine.cpp#L52) | ` dh::production::WorkflowRun::retain_product(ResolvedStep, size_t, fs::path, std::optional<artifacts::VerifiedProduct>) ` | function-lines | 41 | 40 |
| [94](../src/darkhephy/private/production/workflow_run_engine.cpp#L94) | ` dh::production::WorkflowRun::perform_engine(execution::Step) ` | complexity | 15 | 10 |
| [94](../src/darkhephy/private/production/workflow_run_engine.cpp#L94) | ` dh::production::WorkflowRun::perform_engine(execution::Step) ` | function-lines | 77 | 40 |

### [src/darkhephy/private/production/workflow_run_publication.cpp](../src/darkhephy/private/production/workflow_run_publication.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/darkhephy/private/production/workflow_run_publication.cpp#L1) | ` file ` | file-lines | 502 | 300 |
| [69](../src/darkhephy/private/production/workflow_run_publication.cpp#L69) | ` dh::production::WorkflowRun::validate_publication(ResolvedStep, size_t) ` | function-lines | 45 | 40 |
| [115](../src/darkhephy/private/production/workflow_run_publication.cpp#L115) | ` dh::production::WorkflowRun::validate_directory_publication(PublishEffect, size_t) ` | complexity | 12 | 10 |
| [115](../src/darkhephy/private/production/workflow_run_publication.cpp#L115) | ` dh::production::WorkflowRun::validate_directory_publication(PublishEffect, size_t) ` | function-lines | 62 | 40 |
| [178](../src/darkhephy/private/production/workflow_run_publication.cpp#L178) | ` dh::production::WorkflowRun::publish_http(PublishEffect, OperatorProfile, size_t, artifacts::VerifiedProduct, artifacts::ZipExport) ` | complexity | 12 | 10 |
| [178](../src/darkhephy/private/production/workflow_run_publication.cpp#L178) | ` dh::production::WorkflowRun::publish_http(PublishEffect, OperatorProfile, size_t, artifacts::VerifiedProduct, artifacts::ZipExport) ` | function-lines | 77 | 40 |
| [256](../src/darkhephy/private/production/workflow_run_publication.cpp#L256) | ` dh::production::WorkflowRun::validate_smb_destination(fs::path, fs::path, fs::path, fs::path) ` | function-lines | 45 | 40 |
| [328](../src/darkhephy/private/production/workflow_run_publication.cpp#L328) | ` dh::production::WorkflowRun::publish_smb(PublishEffect, StoreResource, OperatorProfile, size_t, std::function<Result<artifacts::Receipt>(const fs::path &)>) ` | complexity | 13 | 10 |
| [328](../src/darkhephy/private/production/workflow_run_publication.cpp#L328) | ` dh::production::WorkflowRun::publish_smb(PublishEffect, StoreResource, OperatorProfile, size_t, std::function<Result<artifacts::Receipt>(const fs::path &)>) ` | function-lines | 82 | 40 |
| [411](../src/darkhephy/private/production/workflow_run_publication.cpp#L411) | ` dh::production::WorkflowRun::perform_publish(execution::Step) ` | complexity | 15 | 10 |
| [411](../src/darkhephy/private/production/workflow_run_publication.cpp#L411) | ` dh::production::WorkflowRun::perform_publish(execution::Step) ` | function-lines | 91 | 40 |

### [src/darkhephy/private/startup.cpp](../src/darkhephy/private/startup.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [49](../src/darkhephy/private/startup.cpp#L49) | ` namespace_definition::project_source(ProjectQuery) ` | complexity | 12 | 10 |
| [49](../src/darkhephy/private/startup.cpp#L49) | ` namespace_definition::project_source(ProjectQuery) ` | function-lines | 54 | 40 |


## Artifact products

### [src/artifacts/private/destination_paths.cpp](../src/artifacts/private/destination_paths.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [166](../src/artifacts/private/destination_paths.cpp#L166) | ` dh::artifacts::authorize_destination(fs::path, fs::path, std::string_view) ` | function-lines | 43 | 40 |
| [210](../src/artifacts/private/destination_paths.cpp#L210) | ` dh::artifacts::resolve_destination(fs::path, fs::path, std::string_view) ` | function-lines | 45 | 40 |

### [src/artifacts/private/editor_archive.cpp](../src/artifacts/private/editor_archive.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [96](../src/artifacts/private/editor_archive.cpp#L96) | ` dh::artifacts::namespace_definition::editor_channel(Manifest) ` | function-lines | 42 | 40 |
| [140](../src/artifacts/private/editor_archive.cpp#L140) | ` dh::artifacts::editor_archive_version(Manifest, ZipExport) ` | complexity | 12 | 10 |
| [140](../src/artifacts/private/editor_archive.cpp#L140) | ` dh::artifacts::editor_archive_version(Manifest, ZipExport) ` | function-lines | 56 | 40 |

### [src/artifacts/private/file_readback_windows.cpp](../src/artifacts/private/file_readback_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/artifacts/private/file_readback_windows.cpp#L1) | ` file ` | file-lines | 316 | 300 |
| [87](../src/artifacts/private/file_readback_windows.cpp#L87) | ` dh::artifacts::verify_artifact_tree(fs::path, fs::path, FileInventory, std::function<Result<void>()>) ` | complexity | 14 | 10 |
| [87](../src/artifacts/private/file_readback_windows.cpp#L87) | ` dh::artifacts::verify_artifact_tree(fs::path, fs::path, FileInventory, std::function<Result<void>()>) ` | function-lines | 79 | 40 |
| [179](../src/artifacts/private/file_readback_windows.cpp#L179) | ` dh::artifacts::stream_open_file(File, fs::path, fs::path, std::function<Result<void>()>) ` | complexity | 15 | 10 |
| [179](../src/artifacts/private/file_readback_windows.cpp#L179) | ` dh::artifacts::stream_open_file(File, fs::path, fs::path, std::function<Result<void>()>) ` | function-lines | 83 | 40 |

### [src/artifacts/private/inventory.cpp](../src/artifacts/private/inventory.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [23](../src/artifacts/private/inventory.cpp#L23) | ` dh::artifacts::validate_inventory(FileInventory) ` | complexity | 12 | 10 |
| [23](../src/artifacts/private/inventory.cpp#L23) | ` dh::artifacts::validate_inventory(FileInventory) ` | function-lines | 56 | 40 |

### [src/artifacts/private/manifest_encoding.cpp](../src/artifacts/private/manifest_encoding.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [21](../src/artifacts/private/manifest_encoding.cpp#L21) | ` dh::artifacts::provenance_json(Origin) ` | complexity | 11 | 10 |
| [21](../src/artifacts/private/manifest_encoding.cpp#L21) | ` dh::artifacts::provenance_json(Origin) ` | function-lines | 56 | 40 |
| [78](../src/artifacts/private/manifest_encoding.cpp#L78) | ` dh::artifacts::directory_manifest(std::string_view, Manifest, DirectorySchema) ` | function-lines | 46 | 40 |

### [src/artifacts/private/manifest_validation.cpp](../src/artifacts/private/manifest_validation.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [47](../src/artifacts/private/manifest_validation.cpp#L47) | ` dh::artifacts::namespace_definition::validate_engine_import(Origin) ` | complexity | 12 | 10 |
| [106](../src/artifacts/private/manifest_validation.cpp#L106) | ` dh::artifacts::namespace_definition::validate_build(Manifest) ` | complexity | 12 | 10 |
| [146](../src/artifacts/private/manifest_validation.cpp#L146) | ` dh::artifacts::namespace_definition::validate_qualification(Manifest) ` | complexity | 12 | 10 |
| [170](../src/artifacts/private/manifest_validation.cpp#L170) | ` dh::artifacts::validate_manifest(Manifest) ` | function-lines | 49 | 40 |

### [src/artifacts/private/product_catalog.cpp](../src/artifacts/private/product_catalog.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [18](../src/artifacts/private/product_catalog.cpp#L18) | ` dh::artifacts::default_logical_name(ProductDescriptor, Origin) ` | complexity | 13 | 10 |
| [18](../src/artifacts/private/product_catalog.cpp#L18) | ` dh::artifacts::default_logical_name(ProductDescriptor, Origin) ` | function-lines | 51 | 40 |

### [src/artifacts/private/product_names.cpp](../src/artifacts/private/product_names.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [17](../src/artifacts/private/product_names.cpp#L17) | ` dh::artifacts::namespace_definition::reserved_device(std::string_view) ` | complexity | 12 | 10 |
| [56](../src/artifacts/private/product_names.cpp#L56) | ` dh::artifacts::validate_path_component(std::string_view) ` | complexity | 12 | 10 |
| [121](../src/artifacts/private/product_names.cpp#L121) | ` dh::artifacts::identity_json(build::Identity) ` | function-lines | 43 | 40 |

### [src/artifacts/private/publication.cpp](../src/artifacts/private/publication.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [8](../src/artifacts/private/publication.cpp#L8) | ` dh::artifacts::namespace_definition::validate_publishable_game(Manifest) ` | complexity | 11 | 10 |
| [37](../src/artifacts/private/publication.cpp#L37) | ` dh::artifacts::namespace_definition::validate_publication(PublicationRequest, VerifiedProduct) ` | complexity | 11 | 10 |
| [77](../src/artifacts/private/publication.cpp#L77) | ` dh::artifacts::publish_verified(PublicationProvider, PublicationRequest, VerifiedProduct, std::function<Result<void>()>, std::function<Result<void>()>) ` | function-lines | 50 | 40 |

### [src/artifacts/private/receipts.cpp](../src/artifacts/private/receipts.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/artifacts/private/receipts.cpp#L1) | ` file ` | file-lines | 324 | 300 |
| [8](../src/artifacts/private/receipts.cpp#L8) | ` dh::artifacts::editor_bundle_receipt(VerifiedProduct, ZipExport) ` | complexity | 11 | 10 |
| [8](../src/artifacts/private/receipts.cpp#L8) | ` dh::artifacts::editor_bundle_receipt(VerifiedProduct, ZipExport) ` | function-lines | 53 | 40 |
| [173](../src/artifacts/private/receipts.cpp#L173) | ` dh::artifacts::http_publication_receipt(PublicationRequest, Manifest, ZipExport, HttpOptions, std::string_view) ` | complexity | 12 | 10 |
| [173](../src/artifacts/private/receipts.cpp#L173) | ` dh::artifacts::http_publication_receipt(PublicationRequest, Manifest, ZipExport, HttpOptions, std::string_view) ` | function-lines | 68 | 40 |
| [253](../src/artifacts/private/receipts.cpp#L253) | ` dh::artifacts::verify_archive_replay(ArchiveDropReceipt, FileEvidence, ArchiveReplayReadback, std::filesystem::path, std::filesystem::path) ` | complexity | 12 | 10 |
| [253](../src/artifacts/private/receipts.cpp#L253) | ` dh::artifacts::verify_archive_replay(ArchiveDropReceipt, FileEvidence, ArchiveReplayReadback, std::filesystem::path, std::filesystem::path) ` | function-lines | 71 | 40 |

### [src/artifacts/private/zip_records.cpp](../src/artifacts/private/zip_records.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [25](../src/artifacts/private/zip_records.cpp#L25) | ` dh::artifacts::entry_record(ZipEntry, bool) ` | complexity | 15 | 10 |
| [25](../src/artifacts/private/zip_records.cpp#L25) | ` dh::artifacts::entry_record(ZipEntry, bool) ` | function-lines | 54 | 40 |

### [src/artifacts/private/zip_verification.cpp](../src/artifacts/private/zip_verification.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [74](../src/artifacts/private/zip_verification.cpp#L74) | ` dh::artifacts::namespace_definition::verify_entry(ZipReader, ZipHashes, FileEvidence, ZipEntry, std::span<unsigned char>, std::function<Result<void>()>) ` | function-lines | 60 | 40 |
| [136](../src/artifacts/private/zip_verification.cpp#L136) | ` dh::artifacts::verify_archive_bytes(ZipInput, ZipHashes, FileInventory, std::function<Result<void>()>) ` | function-lines | 64 | 40 |

### [src/artifacts/private/zip_windows.cpp](../src/artifacts/private/zip_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/artifacts/private/zip_windows.cpp#L1) | ` file ` | file-lines | 546 | 300 |
| [44](../src/artifacts/private/zip_windows.cpp#L44) | ` dh::artifacts::namespace_definition::check_zip_stage(fs::path, FileInventory, DirectoryPins, std::function<Result<void>()>) ` | complexity | 13 | 10 |
| [44](../src/artifacts/private/zip_windows.cpp#L44) | ` dh::artifacts::namespace_definition::check_zip_stage(fs::path, FileInventory, DirectoryPins, std::function<Result<void>()>) ` | function-lines | 65 | 40 |
| [44](../src/artifacts/private/zip_windows.cpp#L44) | ` dh::artifacts::namespace_definition::check_zip_stage(fs::path, FileInventory, DirectoryPins, std::function<Result<void>()>) ` | nesting | 4 | 3 |
| [188](../src/artifacts/private/zip_windows.cpp#L188) | ` dh::artifacts::verify_zip(fs::path, FileInventory, std::function<Result<void>()>) ` | function-lines | 41 | 40 |
| [230](../src/artifacts/private/zip_windows.cpp#L230) | ` dh::artifacts::verify_zip_export(fs::path, Manifest, FileEvidence, std::function<Result<void>()>) ` | complexity | 12 | 10 |
| [230](../src/artifacts/private/zip_windows.cpp#L230) | ` dh::artifacts::verify_zip_export(fs::path, Manifest, FileEvidence, std::function<Result<void>()>) ` | function-lines | 69 | 40 |
| [343](../src/artifacts/private/zip_windows.cpp#L343) | ` dh::artifacts::namespace_definition::pin_export_source(fs::path, fs::path) ` | function-lines | 58 | 40 |
| [402](../src/artifacts/private/zip_windows.cpp#L402) | ` dh::artifacts::namespace_definition::pin_export_destination(PinnedZipPaths, DirectoryPins, FileInventory, std::string_view, std::function<Result<void>()>) ` | function-lines | 54 | 40 |
| [457](../src/artifacts/private/zip_windows.cpp#L457) | ` dh::artifacts::namespace_definition::commit_zip(Manifest, fs::path, fs::path, std::function<Result<void>()>) ` | complexity | 11 | 10 |
| [457](../src/artifacts/private/zip_windows.cpp#L457) | ` dh::artifacts::namespace_definition::commit_zip(Manifest, fs::path, fs::path, std::function<Result<void>()>) ` | function-lines | 62 | 40 |

### [src/artifacts/private/zip_writer.cpp](../src/artifacts/private/zip_writer.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [7](../src/artifacts/private/zip_writer.cpp#L7) | ` dh::artifacts::namespace_definition::write_entry(ZipOutput, ZipSources, FileEvidence, ZipEntry, std::span<unsigned char>, std::function<Result<void>()>) ` | function-lines | 78 | 40 |
| [87](../src/artifacts/private/zip_writer.cpp#L87) | ` dh::artifacts::generate_zip(ZipOutput, ZipSources, FileInventory, std::function<Result<void>()>) ` | complexity | 11 | 10 |
| [87](../src/artifacts/private/zip_writer.cpp#L87) | ` dh::artifacts::generate_zip(ZipOutput, ZipSources, FileInventory, std::function<Result<void>()>) ` | function-lines | 72 | 40 |

### [src/artifacts/public/models/publication_options.hpp](../src/artifacts/public/models/publication_options.hpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [25](../src/artifacts/public/models/publication_options.hpp#L25) | ` dh::artifacts::valid_depot_path(std::string_view) ` | complexity | 11 | 10 |
| [89](../src/artifacts/public/models/publication_options.hpp#L89) | ` dh::artifacts::valid_custom_header(std::string_view, std::string_view) ` | complexity | 14 | 10 |

### [tests/artifacts_test/private/product_test.cpp](../tests/artifacts_test/private/product_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [20](../tests/artifacts_test/private/product_test.cpp#L20) | ` tests::ArtifactProductTests::EditorSourceFormsCompareByValueAndOnlyFullEvidenceAuthorizesWork() ` | function-lines | 44 | 40 |
| [148](../tests/artifacts_test/private/product_test.cpp#L148) | ` tests::ArtifactProductTests::ProductSpecificVerificationPrecedesAnyProviderCall() ` | function-lines | 53 | 40 |
| [231](../tests/artifacts_test/private/product_test.cpp#L231) | ` tests::ArtifactProductTests::UgsReuseRequiresVerifiedMatchingArchivesAndCodeInputs() ` | function-lines | 63 | 40 |

### [tests/artifacts_test/private/zip_test.cpp](../tests/artifacts_test/private/zip_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [143](../tests/artifacts_test/private/zip_test.cpp#L143) | ` tests::ArtifactZipTests::RejectsTamperedArchivesAndRejectsFailedExportsWithoutCommitting() ` | function-lines | 67 | 40 |


## Build

### [build/native-include-map.cs](../build/native-include-map.cs)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../build/native-include-map.cs#L1) | ` file ` | file-lines | 317 | 300 |
| [30](../build/native-include-map.cs#L30) | ` PrepareIncludeViews::Execute ` | complexity | 15 | 10 |
| [30](../build/native-include-map.cs#L30) | ` PrepareIncludeViews::Execute ` | function-lines | 46 | 40 |
| [167](../build/native-include-map.cs#L167) | ` PrepareIncludeViews::EligibleOwners ` | complexity | 11 | 10 |

### [build/native-inventory.props](../build/native-inventory.props)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../build/native-inventory.props#L1) | ` file ` | file-lines | 600 | 300 |

### [examples/ci/jenkins/Jenkinsfile](../examples/ci/jenkins/Jenkinsfile)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../examples/ci/jenkins/Jenkinsfile#L1) | ` closure ` | function-lines | 43 | 40 |

### [examples/ci/teamcity/settings.kts](../examples/ci/teamcity/settings.kts)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [6](../examples/ci/teamcity/settings.kts#L6) | ` lambda_literal ` | function-lines | 52 | 40 |

### [python/build/command_evidence.py](../python/build/command_evidence.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [120](../python/build/command_evidence.py#L120) | ` verify_windows_link ` | complexity | 15 | 10 |
| [120](../python/build/command_evidence.py#L120) | ` verify_windows_link ` | function-lines | 46 | 40 |
| [227](../python/build/command_evidence.py#L227) | ` verify_unix_links ` | complexity | 13 | 10 |
| [227](../python/build/command_evidence.py#L227) | ` verify_unix_links ` | function-lines | 54 | 40 |

### [python/build/compile_probe.py](../python/build/compile_probe.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/build/compile_probe.py#L1) | ` file ` | file-lines | 330 | 300 |
| [223](../python/build/compile_probe.py#L223) | ` verify_negative_probes ` | complexity | 11 | 10 |
| [223](../python/build/compile_probe.py#L223) | ` verify_negative_probes ` | function-lines | 41 | 40 |

### [python/build/microsoft_toolchain_layout.py](../python/build/microsoft_toolchain_layout.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/build/microsoft_toolchain_layout.py#L1) | ` file ` | file-lines | 320 | 300 |
| [43](../python/build/microsoft_toolchain_layout.py#L43) | ` layout_identity ` | complexity | 13 | 10 |
| [43](../python/build/microsoft_toolchain_layout.py#L43) | ` layout_identity ` | nesting | 4 | 3 |
| [94](../python/build/microsoft_toolchain_layout.py#L94) | ` check_catalog ` | complexity | 14 | 10 |
| [208](../python/build/microsoft_toolchain_layout.py#L208) | ` operator_profile ` | function-lines | 67 | 40 |

### [python/build/native_parity.py](../python/build/native_parity.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/build/native_parity.py#L1) | ` file ` | file-lines | 563 | 300 |
| [164](../python/build/native_parity.py#L164) | ` windows_projection ` | complexity | 13 | 10 |
| [164](../python/build/native_parity.py#L164) | ` windows_projection ` | nesting | 4 | 3 |
| [204](../python/build/native_parity.py#L204) | ` unix_projection ` | complexity | 11 | 10 |
| [204](../python/build/native_parity.py#L204) | ` unix_projection ` | function-lines | 47 | 40 |
| [272](../python/build/native_parity.py#L272) | ` verify_outputs ` | complexity | 13 | 10 |
| [364](../python/build/native_parity.py#L364) | ` verify_modes ` | function-lines | 57 | 40 |
| [441](../python/build/native_parity.py#L441) | ` validate_inventory ` | complexity | 15 | 10 |
| [471](../python/build/native_parity.py#L471) | ` main ` | complexity | 12 | 10 |
| [471](../python/build/native_parity.py#L471) | ` main ` | function-lines | 89 | 40 |

### [python/tests/build_checks/run_native_tests.py](../python/tests/build_checks/run_native_tests.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [14](../python/tests/build_checks/run_native_tests.py#L14) | ` qualify_report ` | complexity | 12 | 10 |
| [14](../python/tests/build_checks/run_native_tests.py#L14) | ` qualify_report ` | function-lines | 52 | 40 |

### [python/tests/build_checks/test_build_parity.py](../python/tests/build_checks/test_build_parity.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/tests/build_checks/test_build_parity.py#L1) | ` file ` | file-lines | 420 | 300 |
| [117](../python/tests/build_checks/test_build_parity.py#L117) | ` test_native_rebuild_drops_removed_member ` | function-lines | 84 | 40 |
| [254](../python/tests/build_checks/test_build_parity.py#L254) | ` test_windows_archive_skips_noop_builds_and_drops_removed_members ` | function-lines | 85 | 40 |
| [341](../python/tests/build_checks/test_build_parity.py#L341) | ` test_only_solution_builds_skip_recursive_header_only_references ` | function-lines | 44 | 40 |

### [python/tests/build_checks/test_native_includes.py](../python/tests/build_checks/test_native_includes.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [16](../python/tests/build_checks/test_native_includes.py#L16) | ` test_all_public_paths_and_keys_match_the_audit ` | complexity | 12 | 10 |
| [52](../python/tests/build_checks/test_native_includes.py#L52) | ` include_project ` | function-lines | 49 | 40 |

### [python/tests/build_checks/test_platform.py](../python/tests/build_checks/test_platform.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [12](../python/tests/build_checks/test_platform.py#L12) | ` test_platform_service ` | function-lines | 48 | 40 |

### [src/build_specification/private/specification.cpp](../src/build_specification/private/specification.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [198](../src/build_specification/private/specification.cpp#L198) | ` dh::build::resolve(BuildOperation, BuildOptions, HostTarget) ` | complexity | 15 | 10 |
| [198](../src/build_specification/private/specification.cpp#L198) | ` dh::build::resolve(BuildOperation, BuildOptions, HostTarget) ` | function-lines | 60 | 40 |


## CLI

### [src/cli/private/command_line.cpp](../src/cli/private/command_line.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/cli/private/command_line.cpp#L1) | ` file ` | file-lines | 590 | 300 |
| [147](../src/cli/private/command_line.cpp#L147) | ` dh::cli::namespace_definition::print_help(std::ostream) ` | function-lines | 65 | 40 |
| [243](../src/cli/private/command_line.cpp#L243) | ` dh::cli::namespace_definition::read_option(Options, CommandSpec, std::span<const std::string>, size_t, std::set<Option>) ` | complexity | 14 | 10 |
| [243](../src/cli/private/command_line.cpp#L243) | ` dh::cli::namespace_definition::read_option(Options, CommandSpec, std::span<const std::string>, size_t, std::set<Option>) ` | function-lines | 45 | 40 |
| [289](../src/cli/private/command_line.cpp#L289) | ` dh::cli::namespace_definition::options(std::span<const std::string>) ` | complexity | 13 | 10 |
| [289](../src/cli/private/command_line.cpp#L289) | ` dh::cli::namespace_definition::options(std::span<const std::string>) ` | function-lines | 53 | 40 |
| [360](../src/cli/private/command_line.cpp#L360) | ` dh::cli::namespace_definition::render_doctor(std::ostream, DoctorPresentation, bool) ` | complexity | 13 | 10 |
| [360](../src/cli/private/command_line.cpp#L360) | ` dh::cli::namespace_definition::render_doctor(std::ostream, DoctorPresentation, bool) ` | function-lines | 56 | 40 |

### [src/cli/private/render_environment.cpp](../src/cli/private/render_environment.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/cli/private/render_environment.cpp#L1) | ` file ` | file-lines | 518 | 300 |
| [56](../src/cli/private/render_environment.cpp#L56) | ` dh::cli::print_text_environment(std::ostream, EnvironmentPlan) ` | function-lines | 45 | 40 |
| [102](../src/cli/private/render_environment.cpp#L102) | ` dh::cli::print_json_environment(std::ostream, EnvironmentPlan) ` | complexity | 11 | 10 |
| [102](../src/cli/private/render_environment.cpp#L102) | ` dh::cli::print_json_environment(std::ostream, EnvironmentPlan) ` | function-lines | 81 | 40 |
| [194](../src/cli/private/render_environment.cpp#L194) | ` dh::cli::print_setup_text(std::ostream, EnvironmentPlan, std::string_view) ` | function-lines | 64 | 40 |
| [259](../src/cli/private/render_environment.cpp#L259) | ` dh::cli::print_setup_json(std::ostream, EnvironmentPlan, std::string_view) ` | function-lines | 100 | 40 |
| [421](../src/cli/private/render_environment.cpp#L421) | ` dh::cli::namespace_definition::print_doctor_environment(std::ostream, EnvironmentPlan, bool) ` | complexity | 14 | 10 |
| [421](../src/cli/private/render_environment.cpp#L421) | ` dh::cli::namespace_definition::print_doctor_environment(std::ostream, EnvironmentPlan, bool) ` | function-lines | 62 | 40 |

### [src/cli/private/render_package.cpp](../src/cli/private/render_package.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [18](../src/cli/private/render_package.cpp#L18) | ` dh::cli::print_content_policy(std::ostream, ResolvedContentPolicy, bool, bool) ` | function-lines | 86 | 40 |
| [105](../src/cli/private/render_package.cpp#L105) | ` dh::cli::print_package_options(std::ostream, dh::ResolvedPackageOptions) ` | complexity | 14 | 10 |
| [105](../src/cli/private/render_package.cpp#L105) | ` dh::cli::print_package_options(std::ostream, dh::ResolvedPackageOptions) ` | function-lines | 86 | 40 |

### [src/cli/private/render_run.cpp](../src/cli/private/render_run.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [89](../src/cli/private/render_run.cpp#L89) | ` dh::cli::namespace_definition::print_run_path(std::ostream, std::ostream, RunPath) ` | complexity | 12 | 10 |
| [89](../src/cli/private/render_run.cpp#L89) | ` dh::cli::namespace_definition::print_run_path(std::ostream, std::ostream, RunPath) ` | function-lines | 44 | 40 |
| [156](../src/cli/private/render_run.cpp#L156) | ` dh::cli::print_machine_result(std::ostream, provisioning::MachineInstallResult) ` | function-lines | 51 | 40 |
| [231](../src/cli/private/render_run.cpp#L231) | ` dh::cli::run_reports(std::ostream, std::ostream) ` | function-lines | 44 | 40 |

### [src/cli/private/render_source.cpp](../src/cli/private/render_source.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [13](../src/cli/private/render_source.cpp#L13) | ` dh::cli::print_lifecycle_json(std::ostream, EngineLifecycleReport, auto, auto) ` | function-lines | 76 | 40 |
| [90](../src/cli/private/render_source.cpp#L90) | ` dh::cli::print_lifecycle_text(std::ostream, EngineLifecycleReport, auto, auto) ` | function-lines | 68 | 40 |
| [191](../src/cli/private/render_source.cpp#L191) | ` dh::cli::print_project_source(std::ostream, SourceSnapshot, bool) ` | function-lines | 51 | 40 |

### [src/cli/private/render_workflow.cpp](../src/cli/private/render_workflow.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/cli/private/render_workflow.cpp#L1) | ` file ` | file-lines | 543 | 300 |
| [13](../src/cli/private/render_workflow.cpp#L13) | ` dh::cli::print_build(std::ostream, ResolvedBuild, bool) ` | function-lines | 53 | 40 |
| [67](../src/cli/private/render_workflow.cpp#L67) | ` dh::cli::print_package_publication(std::ostream, ResolvedPlan, ResolvedStep, PublicationReport) ` | function-lines | 50 | 40 |
| [133](../src/cli/private/render_workflow.cpp#L133) | ` dh::cli::print_text_deliverables(std::ostream, ResolvedStep) ` | function-lines | 47 | 40 |
| [181](../src/cli/private/render_workflow.cpp#L181) | ` dh::cli::print_text_step(std::ostream, ResolvedPlan, ResolvedStep, PublicationReport, bool, bool) ` | complexity | 11 | 10 |
| [181](../src/cli/private/render_workflow.cpp#L181) | ` dh::cli::print_text_step(std::ostream, ResolvedPlan, ResolvedStep, PublicationReport, bool, bool) ` | function-lines | 55 | 40 |
| [237](../src/cli/private/render_workflow.cpp#L237) | ` dh::cli::print_text_plan(std::ostream, dh::ResolvedPlan, PublicationReport, EngineLifecycleReport, SourceSnapshot, bool, GitWorkspace) ` | function-lines | 49 | 40 |
| [287](../src/cli/private/render_workflow.cpp#L287) | ` dh::cli::print_step_publication(std::ostream, ResolvedStep, PublicationReport) ` | complexity | 12 | 10 |
| [287](../src/cli/private/render_workflow.cpp#L287) | ` dh::cli::print_step_publication(std::ostream, ResolvedStep, PublicationReport) ` | function-lines | 58 | 40 |
| [406](../src/cli/private/render_workflow.cpp#L406) | ` dh::cli::print_json_step(std::ostream, ResolvedPlan, ResolvedStep, PublicationReport, bool, bool) ` | complexity | 15 | 10 |
| [406](../src/cli/private/render_workflow.cpp#L406) | ` dh::cli::print_json_step(std::ostream, ResolvedPlan, ResolvedStep, PublicationReport, bool, bool) ` | function-lines | 54 | 40 |
| [461](../src/cli/private/render_workflow.cpp#L461) | ` dh::cli::print_json_plan(std::ostream, dh::ResolvedPlan, PublicationReport, EngineLifecycleReport, SourceSnapshot, bool, GitWorkspace) ` | function-lines | 55 | 40 |


## Content policy

### [src/content_policy_contracts/private/policy_definition.cpp](../src/content_policy_contracts/private/policy_definition.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [91](../src/content_policy_contracts/private/policy_definition.cpp#L91) | ` dh::content::normalize_policy(Policy, std::function<Error(const Issue &)>) ` | complexity | 12 | 10 |
| [91](../src/content_policy_contracts/private/policy_definition.cpp#L91) | ` dh::content::normalize_policy(Policy, std::function<Error(const Issue &)>) ` | function-lines | 49 | 40 |


## Core models and Result

### [src/models/public/json_fields.hpp](../src/models/public/json_fields.hpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/models/public/json_fields.hpp#L1) | ` file ` | file-lines | 419 | 300 |
| [56](../src/models/public/json_fields.hpp#L56) | ` dh::json::detail::JsonReader::string() ` | complexity | 11 | 10 |
| [56](../src/models/public/json_fields.hpp#L56) | ` dh::json::detail::JsonReader::string() ` | function-lines | 46 | 40 |
| [56](../src/models/public/json_fields.hpp#L56) | ` dh::json::detail::JsonReader::string() ` | nesting | 4 | 3 |
| [114](../src/models/public/json_fields.hpp#L114) | ` dh::json::detail::JsonReader::number() ` | complexity | 15 | 10 |
| [114](../src/models/public/json_fields.hpp#L114) | ` dh::json::detail::JsonReader::number() ` | function-lines | 41 | 40 |
| [175](../src/models/public/json_fields.hpp#L175) | ` dh::json::detail::JsonReader::value(unsigned) ` | function-lines | 44 | 40 |


## Engine contracts

### [src/engine_contracts/public/adapter.hpp](../src/engine_contracts/public/adapter.hpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [147](../src/engine_contracts/public/adapter.hpp#L147) | ` dh::engine::matches_evidence(EvidenceKind, Product) ` | complexity | 14 | 10 |


## Engineering tooling

### [python/engineering/architecture.py](../python/engineering/architecture.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/engineering/architecture.py#L1) | ` file ` | file-lines | 556 | 300 |
| [202](../python/engineering/architecture.py#L202) | ` includes ` | complexity | 11 | 10 |
| [202](../python/engineering/architecture.py#L202) | ` includes ` | function-lines | 56 | 40 |
| [270](../python/engineering/architecture.py#L270) | ` reference_targets ` | complexity | 11 | 10 |
| [308](../python/engineering/architecture.py#L308) | ` project_membership ` | nesting | 4 | 3 |
| [377](../python/engineering/architecture.py#L377) | ` project_visibility ` | complexity | 13 | 10 |
| [497](../python/engineering/architecture.py#L497) | ` architecture ` | complexity | 14 | 10 |
| [497](../python/engineering/architecture.py#L497) | ` architecture ` | function-lines | 60 | 40 |

### [python/engineering/check_engineering.py](../python/engineering/check_engineering.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/engineering/check_engineering.py#L1) | ` file ` | file-lines | 331 | 300 |
| [254](../python/engineering/check_engineering.py#L254) | ` run ` | complexity | 11 | 10 |
| [254](../python/engineering/check_engineering.py#L254) | ` run ` | function-lines | 50 | 40 |

### [python/engineering/debt.py](../python/engineering/debt.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [37](../python/engineering/debt.py#L37) | ` validate_entry ` | complexity | 14 | 10 |

### [python/engineering/exception_sites.py](../python/engineering/exception_sites.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [120](../python/engineering/exception_sites.py#L120) | ` exception_tokens ` | complexity | 14 | 10 |
| [189](../python/engineering/exception_sites.py#L189) | ` file_inventory ` | complexity | 11 | 10 |

### [python/engineering/explicit_errors.py](../python/engineering/explicit_errors.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [69](../python/engineering/explicit_errors.py#L69) | ` simple_noexcept ` | complexity | 12 | 10 |
| [97](../python/engineering/explicit_errors.py#L97) | ` dependency_translation ` | complexity | 14 | 10 |

### [python/engineering/filesystem_errors.py](../python/engineering/filesystem_errors.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [89](../python/engineering/filesystem_errors.py#L89) | ` declarations ` | complexity | 11 | 10 |
| [89](../python/engineering/filesystem_errors.py#L89) | ` declarations ` | nesting | 4 | 3 |
| [161](../python/engineering/filesystem_errors.py#L161) | ` call_issue ` | complexity | 11 | 10 |

### [python/engineering/includes.py](../python/engineering/includes.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [82](../python/engineering/includes.py#L82) | ` IncludeInventory::__init__ ` | complexity | 14 | 10 |
| [82](../python/engineering/includes.py#L82) | ` IncludeInventory::__init__ ` | function-lines | 44 | 40 |
| [187](../python/engineering/includes.py#L187) | ` IncludeInventory::resolve ` | complexity | 13 | 10 |

### [python/engineering/metrics.py](../python/engineering/metrics.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/engineering/metrics.py#L1) | ` file ` | file-lines | 570 | 300 |
| [276](../python/engineering/metrics.py#L276) | ` branch_points ` | complexity | 11 | 10 |
| [398](../python/engineering/metrics.py#L398) | ` python_shape ` | complexity | 13 | 10 |
| [398](../python/engineering/metrics.py#L398) | ` python_shape ` | function-lines | 44 | 40 |
| [444](../python/engineering/metrics.py#L444) | ` python_functions ` | complexity | 15 | 10 |
| [444](../python/engineering/metrics.py#L444) | ` python_functions ` | nesting | 4 | 3 |

### [python/engineering/native_analysis.py](../python/engineering/native_analysis.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [33](../python/engineering/native_analysis.py#L33) | ` windows_native_units ` | complexity | 12 | 10 |
| [79](../python/engineering/native_analysis.py#L79) | ` native_symbols ` | complexity | 14 | 10 |
| [79](../python/engineering/native_analysis.py#L79) | ` native_symbols ` | function-lines | 43 | 40 |

### [python/engineering/result_access.py](../python/engineering/result_access.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [149](../python/engineering/result_access.py#L149) | ` batch_success ` | complexity | 13 | 10 |
| [224](../python/engineering/result_access.py#L224) | ` visible_facts ` | nesting | 4 | 3 |
| [242](../python/engineering/result_access.py#L242) | ` result_issues ` | complexity | 11 | 10 |

### [python/engineering/source_layout.py](../python/engineering/source_layout.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [76](../python/engineering/source_layout.py#L76) | ` placement_issue ` | complexity | 11 | 10 |
| [136](../python/engineering/source_layout.py#L136) | ` naming_issue ` | complexity | 12 | 10 |

### [python/formatting/block_spacing.py](../python/formatting/block_spacing.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [81](../python/formatting/block_spacing.py#L81) | ` main ` | complexity | 13 | 10 |
| [81](../python/formatting/block_spacing.py#L81) | ` main ` | nesting | 4 | 3 |

### [python/formatting/check_format.py](../python/formatting/check_format.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/formatting/check_format.py#L1) | ` file ` | file-lines | 387 | 300 |
| [136](../python/formatting/check_format.py#L136) | ` bash_spacing ` | complexity | 14 | 10 |
| [240](../python/formatting/check_format.py#L240) | ` workflow_scripts ` | complexity | 13 | 10 |
| [240](../python/formatting/check_format.py#L240) | ` workflow_scripts ` | nesting | 4 | 3 |

### [python/tests/engineering_checks/test_engineering_quality.py](../python/tests/engineering_checks/test_engineering_quality.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/tests/engineering_checks/test_engineering_quality.py#L1) | ` file ` | file-lines | 443 | 300 |

### [python/tests/engineering_checks/test_explicit_errors.py](../python/tests/engineering_checks/test_explicit_errors.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [39](../python/tests/engineering_checks/test_explicit_errors.py#L39) | ` test_accepts_checked_flows_and_ignores_lexical_lookalikes ` | function-lines | 47 | 40 |
| [88](../python/tests/engineering_checks/test_explicit_errors.py#L88) | ` test_rejects_unsafe_native_patterns ` | function-lines | 91 | 40 |


## Environment

### [src/environment/private/dependency_inspection.cpp](../src/environment/private/dependency_inspection.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [144](../src/environment/private/dependency_inspection.cpp#L144) | ` dh::observe_custom_installation(fs::path, RequirementKind) ` | function-lines | 54 | 40 |
| [243](../src/environment/private/dependency_inspection.cpp#L243) | ` dh::environment::inspect_readiness(std::vector<Recipe>, std::string_view, fs::path, bool, ResolveEngineRecipe, ObserveEngineRequirement) ` | function-lines | 44 | 40 |

### [src/environment_contracts/private/recipe_resolution.cpp](../src/environment_contracts/private/recipe_resolution.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/environment_contracts/private/recipe_resolution.cpp#L1) | ` file ` | file-lines | 407 | 300 |
| [205](../src/environment_contracts/private/recipe_resolution.cpp#L205) | ` dh::environment::namespace_definition::RecipeTraversal::visit(RecipeId) ` | function-lines | 70 | 40 |
| [344](../src/environment_contracts/private/recipe_resolution.cpp#L344) | ` dh::environment::require_resolved(Resolution) ` | function-lines | 45 | 40 |


## Execution

### [src/execution/private/step_execution.cpp](../src/execution/private/step_execution.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/execution/private/step_execution.cpp#L1) | ` file ` | file-lines | 383 | 300 |
| [8](../src/execution/private/step_execution.cpp#L8) | ` dh::execution::namespace_definition::requires_verification(ResolvedPlan, std::function<dh::Result<void>(const EnvironmentPlan &)>) ` | complexity | 12 | 10 |
| [8](../src/execution/private/step_execution.cpp#L8) | ` dh::execution::namespace_definition::requires_verification(ResolvedPlan, std::function<dh::Result<void>(const EnvironmentPlan &)>) ` | function-lines | 41 | 40 |
| [163](../src/execution/private/step_execution.cpp#L163) | ` dh::execution::namespace_definition::perform_engine(engine::LowerRequest, engine::LowerPort, engine::CollectPort, RunWork, Cancellation) ` | function-lines | 62 | 40 |
| [320](../src/execution/private/step_execution.cpp#L320) | ` dh::execution::execute(ResolvedPlan, Effects) ` | complexity | 12 | 10 |
| [320](../src/execution/private/step_execution.cpp#L320) | ` dh::execution::execute(ResolvedPlan, Effects) ` | function-lines | 63 | 40 |


## Language and syntax

### [src/language/private/definition_binding.cpp](../src/language/private/definition_binding.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [11](../src/language/private/definition_binding.cpp#L11) | ` dh::language::namespace_definition::bind_entry(Definition, std::string, FieldReads, BoundImports, Inputs) ` | function-lines | 54 | 40 |
| [70](../src/language/private/definition_binding.cpp#L70) | ` dh::parse(std::string_view, std::filesystem::path, Inputs) ` | function-lines | 54 | 40 |

### [src/language/private/entry_binding.cpp](../src/language/private/entry_binding.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/language/private/entry_binding.cpp#L1) | ` file ` | file-lines | 404 | 300 |
| [26](../src/language/private/entry_binding.cpp#L26) | ` dh::language::EntryProjection::receive(EntryEvent) ` | complexity | 15 | 10 |
| [26](../src/language/private/entry_binding.cpp#L26) | ` dh::language::EntryProjection::receive(EntryEvent) ` | function-lines | 42 | 40 |
| [174](../src/language/private/entry_binding.cpp#L174) | ` dh::language::EntryProjection::engine(EntryEvent) ` | complexity | 11 | 10 |
| [174](../src/language/private/entry_binding.cpp#L174) | ` dh::language::EntryProjection::engine(EntryEvent) ` | function-lines | 41 | 40 |
| [253](../src/language/private/entry_binding.cpp#L253) | ` dh::language::EntryProjection::binding(EntryEvent, VariableScope) ` | complexity | 14 | 10 |
| [253](../src/language/private/entry_binding.cpp#L253) | ` dh::language::EntryProjection::binding(EntryEvent, VariableScope) ` | function-lines | 64 | 40 |

### [src/language/private/entry_http.cpp](../src/language/private/entry_http.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [15](../src/language/private/entry_http.cpp#L15) | ` dh::language::EntryProjection::http_field(EntryEvent, HttpStore) ` | complexity | 13 | 10 |
| [15](../src/language/private/entry_http.cpp#L15) | ` dh::language::EntryProjection::http_field(EntryEvent, HttpStore) ` | function-lines | 71 | 40 |
| [150](../src/language/private/entry_http.cpp#L150) | ` dh::language::namespace_definition::valid_http_body_fields(EntryNode, HttpStore) ` | complexity | 13 | 10 |

### [src/language/private/entry_projection.hpp](../src/language/private/entry_projection.hpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [59](../src/language/private/entry_projection.hpp#L59) | ` dh::language::EntryProjection::option(EntryEvent, ValueType) ` | function-lines | 42 | 40 |

### [src/language/private/entry_resources.cpp](../src/language/private/entry_resources.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/language/private/entry_resources.cpp#L1) | ` file ` | file-lines | 511 | 300 |
| [22](../src/language/private/entry_resources.cpp#L22) | ` dh::language::EntryProjection::store(EntryEvent) ` | complexity | 15 | 10 |
| [22](../src/language/private/entry_resources.cpp#L22) | ` dh::language::EntryProjection::store(EntryEvent) ` | function-lines | 50 | 40 |
| [73](../src/language/private/entry_resources.cpp#L73) | ` dh::language::EntryProjection::store_field(EntryEvent, StoreResource) ` | complexity | 12 | 10 |
| [73](../src/language/private/entry_resources.cpp#L73) | ` dh::language::EntryProjection::store_field(EntryEvent, StoreResource) ` | function-lines | 45 | 40 |
| [145](../src/language/private/entry_resources.cpp#L145) | ` dh::language::EntryProjection::validate_store(EntryEvent, StoreResource) ` | complexity | 15 | 10 |
| [145](../src/language/private/entry_resources.cpp#L145) | ` dh::language::EntryProjection::validate_store(EntryEvent, StoreResource) ` | function-lines | 52 | 40 |
| [198](../src/language/private/entry_resources.cpp#L198) | ` dh::language::EntryProjection::environment(EntryEvent) ` | complexity | 11 | 10 |
| [198](../src/language/private/entry_resources.cpp#L198) | ` dh::language::EntryProjection::environment(EntryEvent) ` | function-lines | 49 | 40 |
| [248](../src/language/private/entry_resources.cpp#L248) | ` dh::language::EntryProjection::environment_requirement(EntryEvent, EnvironmentDeclaration) ` | function-lines | 44 | 40 |
| [314](../src/language/private/entry_resources.cpp#L314) | ` dh::language::namespace_definition::policy_location(EntryNode, content::Issue, SourceLocation) ` | nesting | 4 | 3 |
| [348](../src/language/private/entry_resources.cpp#L348) | ` dh::language::EntryProjection::content_policy(EntryEvent) ` | function-lines | 56 | 40 |
| [405](../src/language/private/entry_resources.cpp#L405) | ` dh::language::EntryProjection::policy_field(EntryEvent, content::Policy) ` | function-lines | 52 | 40 |
| [458](../src/language/private/entry_resources.cpp#L458) | ` dh::language::EntryProjection::secret(EntryEvent) ` | complexity | 11 | 10 |
| [458](../src/language/private/entry_resources.cpp#L458) | ` dh::language::EntryProjection::secret(EntryEvent) ` | function-lines | 53 | 40 |

### [src/language/private/entry_steps.cpp](../src/language/private/entry_steps.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/language/private/entry_steps.cpp#L1) | ` file ` | file-lines | 366 | 300 |
| [24](../src/language/private/entry_steps.cpp#L24) | ` dh::language::EntryProjection::pipeline(EntryEvent) ` | complexity | 13 | 10 |
| [24](../src/language/private/entry_steps.cpp#L24) | ` dh::language::EntryProjection::pipeline(EntryEvent) ` | function-lines | 57 | 40 |
| [82](../src/language/private/entry_steps.cpp#L82) | ` dh::language::EntryProjection::step_value(EntryEvent, Step) ` | complexity | 14 | 10 |
| [82](../src/language/private/entry_steps.cpp#L82) | ` dh::language::EntryProjection::step_value(EntryEvent, Step) ` | function-lines | 53 | 40 |
| [136](../src/language/private/entry_steps.cpp#L136) | ` dh::language::EntryProjection::bundle_option(EntryEvent, EditorBundleOptions) ` | function-lines | 49 | 40 |
| [186](../src/language/private/entry_steps.cpp#L186) | ` dh::language::EntryProjection::build_option(EntryEvent, Step) ` | complexity | 13 | 10 |
| [186](../src/language/private/entry_steps.cpp#L186) | ` dh::language::EntryProjection::build_option(EntryEvent, Step) ` | function-lines | 75 | 40 |

### [src/language/private/field_reads.cpp](../src/language/private/field_reads.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/language/private/field_reads.cpp#L1) | ` file ` | file-lines | 552 | 300 |
| [40](../src/language/private/field_reads.cpp#L40) | ` dh::language::namespace_definition::FieldBinder::bind(Located<T>, ValueType) ` | function-lines | 42 | 40 |
| [84](../src/language/private/field_reads.cpp#L84) | ` dh::language::namespace_definition::FieldBinder::assign_bound(Located<T>, VariableValue, VariableSource) ` | complexity | 13 | 10 |
| [125](../src/language/private/field_reads.cpp#L125) | ` dh::language::namespace_definition::FieldBinder::bind_package_name(std::optional<Located<PackageName>>) ` | function-lines | 56 | 40 |
| [193](../src/language/private/field_reads.cpp#L193) | ` dh::language::namespace_definition::FieldBinder::expand_package_name(Located<PackageName>, VariableReference, bool) ` | complexity | 13 | 10 |
| [193](../src/language/private/field_reads.cpp#L193) | ` dh::language::namespace_definition::FieldBinder::expand_package_name(Located<PackageName>, VariableReference, bool) ` | function-lines | 55 | 40 |
| [308](../src/language/private/field_reads.cpp#L308) | ` dh::language::namespace_definition::bind_http_body(Definition, HttpStore, FieldReads, BoundImports) ` | complexity | 13 | 10 |
| [308](../src/language/private/field_reads.cpp#L308) | ` dh::language::namespace_definition::bind_http_body(Definition, HttpStore, FieldReads, BoundImports) ` | function-lines | 58 | 40 |
| [370](../src/language/private/field_reads.cpp#L370) | ` dh::language::namespace_definition::bind_step_fields(Step, FieldBinder) ` | complexity | 14 | 10 |
| [370](../src/language/private/field_reads.cpp#L370) | ` dh::language::namespace_definition::bind_step_fields(Step, FieldBinder) ` | function-lines | 81 | 40 |
| [453](../src/language/private/field_reads.cpp#L453) | ` dh::language::bind_definition_fields(Definition, std::string, FieldReads, BoundImports) ` | complexity | 13 | 10 |
| [453](../src/language/private/field_reads.cpp#L453) | ` dh::language::bind_definition_fields(Definition, std::string, FieldReads, BoundImports) ` | function-lines | 99 | 40 |

### [src/language/private/inputs.cpp](../src/language/private/inputs.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [11](../src/language/private/inputs.cpp#L11) | ` dh::language::namespace_definition::external_input(Definition, ValueType, std::string_view) ` | complexity | 15 | 10 |
| [81](../src/language/private/inputs.cpp#L81) | ` dh::language::namespace_definition::apply_input(Definition, Inputs, std::string, Variable, EnvironmentValues) ` | complexity | 14 | 10 |
| [81](../src/language/private/inputs.cpp#L81) | ` dh::language::namespace_definition::apply_input(Definition, Inputs, std::string, Variable, EnvironmentValues) ` | function-lines | 60 | 40 |

### [src/language/private/interpolation.cpp](../src/language/private/interpolation.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [6](../src/language/private/interpolation.cpp#L6) | ` dh::language::append_scalar(std::string, VariableValue) ` | complexity | 11 | 10 |
| [6](../src/language/private/interpolation.cpp#L6) | ` dh::language::append_scalar(std::string, VariableValue) ` | function-lines | 51 | 40 |
| [77](../src/language/private/interpolation.cpp#L77) | ` dh::language::bind_template(StringTemplate, Definition, VariableScope, BoundImports, VariableScope, TemplateBinding) ` | function-lines | 54 | 40 |

### [src/language/private/modules.cpp](../src/language/private/modules.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [54](../src/language/private/modules.cpp#L54) | ` dh::language::namespace_definition::read_module_declarations(std::string_view, std::string_view, VariableScope, Imports) ` | function-lines | 65 | 40 |
| [198](../src/language/private/modules.cpp#L198) | ` dh::language::bind_modules(Definition, Imports, std::filesystem::path) ` | complexity | 13 | 10 |
| [198](../src/language/private/modules.cpp#L198) | ` dh::language::bind_modules(Definition, Imports, std::filesystem::path) ` | function-lines | 76 | 40 |

### [src/language/private/profile.cpp](../src/language/private/profile.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [23](../src/language/private/profile.cpp#L23) | ` dh::language::ProfileReader::profile_field(HostProfile, std::string) ` | function-lines | 50 | 40 |
| [133](../src/language/private/profile.cpp#L133) | ` dh::language::ProfileReader::read_store(HostProfile, std::string) ` | complexity | 11 | 10 |
| [133](../src/language/private/profile.cpp#L133) | ` dh::language::ProfileReader::read_store(HostProfile, std::string) ` | function-lines | 59 | 40 |
| [193](../src/language/private/profile.cpp#L193) | ` dh::language::ProfileReader::http_field(HttpGrant, std::string) ` | function-lines | 48 | 40 |

### [src/language/private/profile_preparation.cpp](../src/language/private/profile_preparation.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/language/private/profile_preparation.cpp#L1) | ` file ` | file-lines | 406 | 300 |
| [42](../src/language/private/profile_preparation.cpp#L42) | ` dh::language::ProfileReader::managed_field(ManagedEntry, bool, std::string) ` | complexity | 14 | 10 |
| [42](../src/language/private/profile_preparation.cpp#L42) | ` dh::language::ProfileReader::managed_field(ManagedEntry, bool, std::string) ` | function-lines | 68 | 40 |
| [111](../src/language/private/profile_preparation.cpp#L111) | ` dh::language::ProfileReader::managed_recipe_field(ManagedEntry, std::string) ` | complexity | 12 | 10 |
| [111](../src/language/private/profile_preparation.cpp#L111) | ` dh::language::ProfileReader::managed_recipe_field(ManagedEntry, std::string) ` | function-lines | 62 | 40 |
| [174](../src/language/private/profile_preparation.cpp#L174) | ` dh::language::ProfileReader::managed_entry(provisioning::MachineInstallPolicy, bool, std::string) ` | complexity | 14 | 10 |
| [174](../src/language/private/profile_preparation.cpp#L174) | ` dh::language::ProfileReader::managed_entry(provisioning::MachineInstallPolicy, bool, std::string) ` | function-lines | 65 | 40 |
| [306](../src/language/private/profile_preparation.cpp#L306) | ` dh::language::ProfileReader::read_preparation_grant() ` | complexity | 13 | 10 |
| [306](../src/language/private/profile_preparation.cpp#L306) | ` dh::language::ProfileReader::read_preparation_grant() ` | function-lines | 100 | 40 |

### [src/language/private/profile_reader.hpp](../src/language/private/profile_reader.hpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [83](../src/language/private/profile_reader.hpp#L83) | ` dh::language::ProfileReader::read_fields(ReadValue) ` | function-lines | 47 | 40 |

### [src/language/private/profile_secrets.cpp](../src/language/private/profile_secrets.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [23](../src/language/private/profile_secrets.cpp#L23) | ` dh::language::ProfileReader::read_secret_grant() ` | function-lines | 43 | 40 |
| [106](../src/language/private/profile_secrets.cpp#L106) | ` dh::language::ProfileReader::read_secret_access() ` | function-lines | 42 | 40 |

### [src/language/private/resources.cpp](../src/language/private/resources.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [28](../src/language/private/resources.cpp#L28) | ` dh::language::bind_resource(Definition, std::string, std::optional<ValueType>, VariableSource) ` | complexity | 15 | 10 |
| [28](../src/language/private/resources.cpp#L28) | ` dh::language::bind_resource(Definition, std::string, std::optional<ValueType>, VariableSource) ` | function-lines | 72 | 40 |

### [src/language/private/scope.cpp](../src/language/private/scope.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [11](../src/language/private/scope.cpp#L11) | ` dh::language::namespace_definition::external_value(VariableReference, BoundImports, VariableScope) ` | function-lines | 48 | 40 |
| [115](../src/language/private/scope.cpp#L115) | ` dh::language::namespace_definition::bind_initializer(Variable, Definition, VariableScope, BoundImports, VariableScope, TemplateBinding) ` | function-lines | 41 | 40 |
| [158](../src/language/private/scope.cpp#L158) | ` dh::language::bind_variables(Definition, VariableScope, BoundImports, VariableScope, TemplateBinding) ` | complexity | 12 | 10 |
| [158](../src/language/private/scope.cpp#L158) | ` dh::language::bind_variables(Definition, VariableScope, BoundImports, VariableScope, TemplateBinding) ` | function-lines | 75 | 40 |
| [158](../src/language/private/scope.cpp#L158) | ` dh::language::bind_variables(Definition, VariableScope, BoundImports, VariableScope, TemplateBinding) ` | nesting | 4 | 3 |

### [src/language/private/types.cpp](../src/language/private/types.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/language/private/types.cpp#L1) | ` file ` | file-lines | 372 | 300 |
| [180](../src/language/private/types.cpp#L180) | ` dh::language::namespace_definition::enum_initializer(std::string_view, std::string_view, std::optional<ValueType>, SourceLocation) ` | complexity | 12 | 10 |
| [180](../src/language/private/types.cpp#L180) | ` dh::language::namespace_definition::enum_initializer(std::string_view, std::string_view, std::optional<ValueType>, SourceLocation) ` | function-lines | 76 | 40 |
| [259](../src/language/private/types.cpp#L259) | ` dh::language::set_initializer(Variable, Located<Initializer>, std::string_view) ` | complexity | 14 | 10 |
| [259](../src/language/private/types.cpp#L259) | ` dh::language::set_initializer(Variable, Located<Initializer>, std::string_view) ` | function-lines | 78 | 40 |

### [src/syntax/private/entry.cpp](../src/syntax/private/entry.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/syntax/private/entry.cpp#L1) | ` file ` | file-lines | 472 | 300 |
| [10](../src/syntax/private/entry.cpp#L10) | ` dh::syntax::namespace_definition::entry_kind(EntryDeclaration) ` | complexity | 11 | 10 |
| [66](../src/syntax/private/entry.cpp#L66) | ` dh::syntax::EntryParser::parse() ` | complexity | 13 | 10 |
| [66](../src/syntax/private/entry.cpp#L66) | ` dh::syntax::EntryParser::parse() ` | function-lines | 73 | 40 |
| [140](../src/syntax/private/entry.cpp#L140) | ` dh::syntax::EntryParser::declaration(EntryNode) ` | complexity | 13 | 10 |
| [140](../src/syntax/private/entry.cpp#L140) | ` dh::syntax::EntryParser::declaration(EntryNode) ` | function-lines | 50 | 40 |
| [336](../src/syntax/private/entry.cpp#L336) | ` dh::syntax::EntryParser::parameter(EntryNode) ` | function-lines | 60 | 40 |

### [src/syntax/private/entry_resources.cpp](../src/syntax/private/entry_resources.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/syntax/private/entry_resources.cpp#L1) | ` file ` | file-lines | 494 | 300 |
| [56](../src/syntax/private/entry_resources.cpp#L56) | ` dh::syntax::EntryParser::engine(EntryNode) ` | function-lines | 57 | 40 |
| [114](../src/syntax/private/entry_resources.cpp#L114) | ` dh::syntax::EntryParser::named_fields(EntryNode, Kind) ` | complexity | 13 | 10 |
| [114](../src/syntax/private/entry_resources.cpp#L114) | ` dh::syntax::EntryParser::named_fields(EntryNode, Kind) ` | function-lines | 68 | 40 |
| [218](../src/syntax/private/entry_resources.cpp#L218) | ` dh::syntax::EntryParser::store_field(EntryNode, EntryField, SourceLocation) ` | complexity | 14 | 10 |
| [253](../src/syntax/private/entry_resources.cpp#L253) | ` dh::syntax::EntryParser::environment(EntryNode) ` | complexity | 13 | 10 |
| [253](../src/syntax/private/entry_resources.cpp#L253) | ` dh::syntax::EntryParser::environment(EntryNode) ` | function-lines | 79 | 40 |
| [333](../src/syntax/private/entry_resources.cpp#L333) | ` dh::syntax::EntryParser::requirement(EntryNode, EntryNode) ` | function-lines | 44 | 40 |
| [378](../src/syntax/private/entry_resources.cpp#L378) | ` dh::syntax::EntryParser::content_policy(EntryNode) ` | complexity | 11 | 10 |
| [378](../src/syntax/private/entry_resources.cpp#L378) | ` dh::syntax::EntryParser::content_policy(EntryNode) ` | function-lines | 62 | 40 |
| [441](../src/syntax/private/entry_resources.cpp#L441) | ` dh::syntax::EntryParser::secret(EntryNode, std::string_view, bool) ` | complexity | 12 | 10 |
| [441](../src/syntax/private/entry_resources.cpp#L441) | ` dh::syntax::EntryParser::secret(EntryNode, std::string_view, bool) ` | function-lines | 53 | 40 |

### [src/syntax/private/entry_steps.cpp](../src/syntax/private/entry_steps.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/syntax/private/entry_steps.cpp#L1) | ` file ` | file-lines | 399 | 300 |
| [61](../src/syntax/private/entry_steps.cpp#L61) | ` dh::syntax::EntryParser::pipeline(EntryNode) ` | complexity | 14 | 10 |
| [61](../src/syntax/private/entry_steps.cpp#L61) | ` dh::syntax::EntryParser::pipeline(EntryNode) ` | function-lines | 70 | 40 |
| [161](../src/syntax/private/entry_steps.cpp#L161) | ` dh::syntax::EntryParser::step(EntryNode, EntryNode) ` | complexity | 14 | 10 |
| [161](../src/syntax/private/entry_steps.cpp#L161) | ` dh::syntax::EntryParser::step(EntryNode, EntryNode) ` | function-lines | 45 | 40 |
| [207](../src/syntax/private/entry_steps.cpp#L207) | ` dh::syntax::EntryParser::build_options(EntryNode) ` | complexity | 12 | 10 |
| [207](../src/syntax/private/entry_steps.cpp#L207) | ` dh::syntax::EntryParser::build_options(EntryNode) ` | function-lines | 66 | 40 |
| [274](../src/syntax/private/entry_steps.cpp#L274) | ` dh::syntax::EntryParser::publish(EntryNode) ` | complexity | 11 | 10 |
| [274](../src/syntax/private/entry_steps.cpp#L274) | ` dh::syntax::EntryParser::publish(EntryNode) ` | function-lines | 49 | 40 |

### [src/syntax/private/entry_values.cpp](../src/syntax/private/entry_values.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [95](../src/syntax/private/entry_values.cpp#L95) | ` dh::syntax::EntryParser::parse_value(Form, std::string_view) ` | complexity | 14 | 10 |
| [158](../src/syntax/private/entry_values.cpp#L158) | ` dh::syntax::EntryParser::array(EntryNode, Form, std::string_view) ` | complexity | 12 | 10 |
| [158](../src/syntax/private/entry_values.cpp#L158) | ` dh::syntax::EntryParser::array(EntryNode, Form, std::string_view) ` | function-lines | 59 | 40 |

### [src/syntax/private/grammar.cpp](../src/syntax/private/grammar.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/syntax/private/grammar.cpp#L1) | ` file ` | file-lines | 305 | 300 |
| [52](../src/syntax/private/grammar.cpp#L52) | ` dh::syntax::Grammar::read_initializer() ` | complexity | 14 | 10 |
| [52](../src/syntax/private/grammar.cpp#L52) | ` dh::syntax::Grammar::read_initializer() ` | function-lines | 85 | 40 |
| [155](../src/syntax/private/grammar.cpp#L155) | ` dh::syntax::Grammar::next_module_declaration() ` | function-lines | 43 | 40 |
| [262](../src/syntax/private/grammar.cpp#L262) | ` dh::syntax::parse_module(std::string_view, std::string_view, ModuleObserver) ` | function-lines | 43 | 40 |

### [src/syntax/private/lexer.cpp](../src/syntax/private/lexer.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/syntax/private/lexer.cpp#L1) | ` file ` | file-lines | 538 | 300 |
| [42](../src/syntax/private/lexer.cpp#L42) | ` dh::syntax::namespace_definition::token_name(SourceToken) ` | complexity | 14 | 10 |
| [215](../src/syntax/private/lexer.cpp#L215) | ` dh::syntax::Lexer::bare_kind(bool) ` | complexity | 12 | 10 |
| [421](../src/syntax/private/lexer.cpp#L421) | ` dh::syntax::Lexer::quoted(std::vector<Interpolation>) ` | complexity | 13 | 10 |
| [421](../src/syntax/private/lexer.cpp#L421) | ` dh::syntax::Lexer::quoted(std::vector<Interpolation>) ` | function-lines | 63 | 40 |

### [src/syntax/private/source_text.cpp](../src/syntax/private/source_text.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [29](../src/syntax/private/source_text.cpp#L29) | ` dh::syntax::Lexer::read_edition() ` | function-lines | 45 | 40 |

### [tests/language_test/private/definition_binding_test.cpp](../tests/language_test/private/definition_binding_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../tests/language_test/private/definition_binding_test.cpp#L1) | ` file ` | file-lines | 547 | 300 |


## Platform

### [src/platform_contracts/public/bounded_metadata.hpp](../src/platform_contracts/public/bounded_metadata.hpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [11](../src/platform_contracts/public/bounded_metadata.hpp#L11) | ` dh::platform::read_metadata(std::filesystem::path, std::string_view) ` | function-lines | 41 | 40 |

### [src/platform_contracts/public/windows_files.hpp](../src/platform_contracts/public/windows_files.hpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/platform_contracts/public/windows_files.hpp#L1) | ` file ` | file-lines | 580 | 300 |

### [src/platform_services/private/effects_windows.cpp](../src/platform_services/private/effects_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/platform_services/private/effects_windows.cpp#L1) | ` file ` | file-lines | 405 | 300 |
| [60](../src/platform_services/private/effects_windows.cpp#L60) | ` dh::platform::environment_value(std::string_view) ` | function-lines | 45 | 40 |
| [155](../src/platform_services/private/effects_windows.cpp#L155) | ` dh::platform::windows_executable(std::filesystem::path) ` | complexity | 13 | 10 |
| [155](../src/platform_services/private/effects_windows.cpp#L155) | ` dh::platform::windows_executable(std::filesystem::path) ` | function-lines | 41 | 40 |
| [329](../src/platform_services/private/effects_windows.cpp#L329) | ` dh::platform::with_session_lock(std::wstring_view, std::function<Result<void>()>, std::function<Result<void>()>, std::string_view, std::string_view) ` | function-lines | 55 | 40 |

### [src/platform_services/private/observation_windows.cpp](../src/platform_services/private/observation_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [58](../src/platform_services/private/observation_windows.cpp#L58) | ` dh::platform::registry_subkeys(RegistryHive, std::wstring, std::string_view) ` | function-lines | 41 | 40 |

### [src/platform_services/private/process_posix.cpp](../src/platform_services/private/process_posix.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/platform_services/private/process_posix.cpp#L1) | ` file ` | file-lines | 415 | 300 |
| [308](../src/platform_services/private/process_posix.cpp#L308) | ` dh::platform::namespace_definition::wait_for_exit(Child, ProcessRequest) ` | complexity | 11 | 10 |
| [340](../src/platform_services/private/process_posix.cpp#L340) | ` dh::platform::namespace_definition::spawn(ProcessRequest, std::filesystem::path) ` | function-lines | 49 | 40 |

### [src/platform_services/private/process_windows.cpp](../src/platform_services/private/process_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/platform_services/private/process_windows.cpp#L1) | ` file ` | file-lines | 599 | 300 |
| [29](../src/platform_services/private/process_windows.cpp#L29) | ` dh::platform::namespace_definition::child_environment(ProcessContext) ` | function-lines | 57 | 40 |
| [242](../src/platform_services/private/process_windows.cpp#L242) | ` dh::platform::namespace_definition::Streams::open(ProcessRequest, bool) ` | complexity | 12 | 10 |
| [473](../src/platform_services/private/process_windows.cpp#L473) | ` dh::platform::namespace_definition::wait_for_exit(ProcessRequest, ProcessTree, HANDLE) ` | complexity | 14 | 10 |
| [473](../src/platform_services/private/process_windows.cpp#L473) | ` dh::platform::namespace_definition::wait_for_exit(ProcessRequest, ProcessTree, HANDLE) ` | function-lines | 57 | 40 |

### [tests/platform_fixture/private/host_probe.cpp](../tests/platform_fixture/private/host_probe.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [85](../tests/platform_fixture/private/host_probe.cpp#L85) | ` namespace_definition::verify_files(fs::path) ` | complexity | 14 | 10 |
| [144](../tests/platform_fixture/private/host_probe.cpp#L144) | ` namespace_definition::exercise(fs::path, fs::path, std::string_view) ` | complexity | 15 | 10 |
| [144](../tests/platform_fixture/private/host_probe.cpp#L144) | ` namespace_definition::exercise(fs::path, fs::path, std::string_view) ` | function-lines | 47 | 40 |


## Provisioning

### [python/provisioning/perforce_engine_import.py](../python/provisioning/perforce_engine_import.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/provisioning/perforce_engine_import.py#L1) | ` file ` | file-lines | 364 | 300 |
| [56](../python/provisioning/perforce_engine_import.py#L56) | ` inventory ` | complexity | 14 | 10 |
| [198](../python/provisioning/perforce_engine_import.py#L198) | ` combine_attestation ` | complexity | 15 | 10 |
| [198](../python/provisioning/perforce_engine_import.py#L198) | ` combine_attestation ` | function-lines | 45 | 40 |
| [259](../python/provisioning/perforce_engine_import.py#L259) | ` write_attestation ` | complexity | 14 | 10 |
| [259](../python/provisioning/perforce_engine_import.py#L259) | ` write_attestation ` | function-lines | 42 | 40 |
| [303](../python/provisioning/perforce_engine_import.py#L303) | ` main ` | function-lines | 58 | 40 |
| [303](../python/provisioning/perforce_engine_import.py#L303) | ` main ` | nesting | 4 | 3 |

### [src/provisioning/private/archive_windows.cpp](../src/provisioning/private/archive_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/provisioning/private/archive_windows.cpp#L1) | ` file ` | file-lines | 466 | 300 |
| [142](../src/provisioning/private/archive_windows.cpp#L142) | ` dh::provisioning::detail::namespace_definition::register_prefix(Entries, fs::path, bool, fs::path) ` | complexity | 11 | 10 |
| [182](../src/provisioning/private/archive_windows.cpp#L182) | ` dh::provisioning::detail::namespace_definition::register_entry(Entries, std::string_view, bool, fs::path) ` | function-lines | 42 | 40 |
| [255](../src/provisioning/private/archive_windows.cpp#L255) | ` dh::provisioning::detail::namespace_definition::unpack_file(std::istream, fs::path, std::uint64_t, Cancellation) ` | function-lines | 45 | 40 |
| [357](../src/provisioning/private/archive_windows.cpp#L357) | ` dh::provisioning::detail::namespace_definition::extract_member(std::istream, Block, Entries, std::set<fs::path>, fs::path, Cancellation) ` | complexity | 15 | 10 |
| [357](../src/provisioning/private/archive_windows.cpp#L357) | ` dh::provisioning::detail::namespace_definition::extract_member(std::istream, Block, Entries, std::set<fs::path>, fs::path, Cancellation) ` | function-lines | 57 | 40 |
| [416](../src/provisioning/private/archive_windows.cpp#L416) | ` dh::provisioning::detail::scan_archive(fs::path, fs::path, Cancellation) ` | function-lines | 50 | 40 |

### [src/provisioning/private/handoff.cpp](../src/provisioning/private/handoff.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [90](../src/provisioning/private/handoff.cpp#L90) | ` dh::provisioning::prepare_machine_requirements(std::span<const PlannedDependency>, std::span<const MachineInstallAction>, MachineHandoff, MachineInstall) ` | complexity | 13 | 10 |
| [90](../src/provisioning/private/handoff.cpp#L90) | ` dh::provisioning::prepare_machine_requirements(std::span<const PlannedDependency>, std::span<const MachineInstallAction>, MachineHandoff, MachineInstall) ` | function-lines | 70 | 40 |
| [161](../src/provisioning/private/handoff.cpp#L161) | ` dh::provisioning::detail::machine_recovery_gate(MachineRecovery, MachineBoot, bool) ` | complexity | 11 | 10 |
| [161](../src/provisioning/private/handoff.cpp#L161) | ` dh::provisioning::detail::machine_recovery_gate(MachineRecovery, MachineBoot, bool) ` | function-lines | 42 | 40 |

### [src/provisioning/private/installer_windows.cpp](../src/provisioning/private/installer_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/provisioning/private/installer_windows.cpp#L1) | ` file ` | file-lines | 321 | 300 |
| [61](../src/provisioning/private/installer_windows.cpp#L61) | ` dh::provisioning::detail::namespace_definition::limited_token(fs::path) ` | complexity | 11 | 10 |
| [61](../src/provisioning/private/installer_windows.cpp#L61) | ` dh::provisioning::detail::namespace_definition::limited_token(fs::path) ` | function-lines | 86 | 40 |
| [233](../src/provisioning/private/installer_windows.cpp#L233) | ` dh::provisioning::detail::run_installer(fs::path, fs::path, fs::path, Cancellation) ` | complexity | 12 | 10 |
| [233](../src/provisioning/private/installer_windows.cpp#L233) | ` dh::provisioning::detail::run_installer(fs::path, fs::path, fs::path, Cancellation) ` | function-lines | 88 | 40 |

### [src/provisioning/private/machine_inputs_windows.cpp](../src/provisioning/private/machine_inputs_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/provisioning/private/machine_inputs_windows.cpp#L1) | ` file ` | file-lines | 305 | 300 |
| [21](../src/provisioning/private/machine_inputs_windows.cpp#L21) | ` dh::provisioning::namespace_definition::LockedInputs::open(fs::path, bool, bool) ` | complexity | 14 | 10 |
| [21](../src/provisioning/private/machine_inputs_windows.cpp#L21) | ` dh::provisioning::namespace_definition::LockedInputs::open(fs::path, bool, bool) ` | function-lines | 62 | 40 |
| [84](../src/provisioning/private/machine_inputs_windows.cpp#L84) | ` dh::provisioning::namespace_definition::LockedInputs::lock_parents(fs::path) ` | complexity | 12 | 10 |
| [84](../src/provisioning/private/machine_inputs_windows.cpp#L84) | ` dh::provisioning::namespace_definition::LockedInputs::lock_parents(fs::path) ` | function-lines | 46 | 40 |
| [131](../src/provisioning/private/machine_inputs_windows.cpp#L131) | ` dh::provisioning::namespace_definition::LockedInputs::lock_layout(fs::path, Cancellation) ` | function-lines | 54 | 40 |

### [src/provisioning/private/machine_journal_windows.cpp](../src/provisioning/private/machine_journal_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/provisioning/private/machine_journal_windows.cpp#L1) | ` file ` | file-lines | 416 | 300 |
| [21](../src/provisioning/private/machine_journal_windows.cpp#L21) | ` dh::provisioning::namespace_definition::MachineLock::acquire(wchar_t, bool, Cancellation) ` | complexity | 12 | 10 |
| [21](../src/provisioning/private/machine_journal_windows.cpp#L21) | ` dh::provisioning::namespace_definition::MachineLock::acquire(wchar_t, bool, Cancellation) ` | function-lines | 49 | 40 |
| [95](../src/provisioning/private/machine_journal_windows.cpp#L95) | ` dh::provisioning::namespace_definition::windows_boot() ` | function-lines | 46 | 40 |
| [175](../src/provisioning/private/machine_journal_windows.cpp#L175) | ` dh::provisioning::namespace_definition::MachineJournal::read() ` | function-lines | 42 | 40 |

### [src/provisioning/private/machine_phase_windows.cpp](../src/provisioning/private/machine_phase_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/provisioning/private/machine_phase_windows.cpp#L1) | ` file ` | file-lines | 511 | 300 |
| [132](../src/provisioning/private/machine_phase_windows.cpp#L132) | ` dh::provisioning::namespace_definition::launch_registered_install(MachineInstallAction, detail::MachineJournalPort, unsigned, bool, Cancellation) ` | function-lines | 41 | 40 |
| [208](../src/provisioning/private/machine_phase_windows.cpp#L208) | ` dh::provisioning::namespace_definition::verify_locked_phase(detail::MachineJournalPort, unsigned, MachineInstallWork, Cancellation) ` | function-lines | 52 | 40 |
| [263](../src/provisioning/private/machine_phase_windows.cpp#L263) | ` dh::provisioning::detail::execute_machine_install(MachineInstallAction, MachineProbe, MachineLauncher, Cancellation, bool) ` | complexity | 12 | 10 |
| [263](../src/provisioning/private/machine_phase_windows.cpp#L263) | ` dh::provisioning::detail::execute_machine_install(MachineInstallAction, MachineProbe, MachineLauncher, Cancellation, bool) ` | function-lines | 65 | 40 |
| [329](../src/provisioning/private/machine_phase_windows.cpp#L329) | ` dh::provisioning::detail::verify_machine_install_inputs(MachineInstallAction, MachinePolicyReader, Cancellation) ` | complexity | 11 | 10 |
| [329](../src/provisioning/private/machine_phase_windows.cpp#L329) | ` dh::provisioning::detail::verify_machine_install_inputs(MachineInstallAction, MachinePolicyReader, Cancellation) ` | function-lines | 71 | 40 |
| [437](../src/provisioning/private/machine_phase_windows.cpp#L437) | ` dh::provisioning::run_machine_install_phase(std::span<const MachineComponent>, MachineInstallWork, Cancellation) ` | function-lines | 42 | 40 |
| [480](../src/provisioning/private/machine_phase_windows.cpp#L480) | ` dh::provisioning::detail::decode_machine_recovery(std::span<const unsigned long>) ` | complexity | 13 | 10 |

### [src/provisioning/private/machine_process_windows.cpp](../src/provisioning/private/machine_process_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/provisioning/private/machine_process_windows.cpp#L1) | ` file ` | file-lines | 516 | 300 |
| [36](../src/provisioning/private/machine_process_windows.cpp#L36) | ` dh::provisioning::namespace_definition::installer_environment(fs::path) ` | function-lines | 58 | 40 |
| [154](../src/provisioning/private/machine_process_windows.cpp#L154) | ` dh::provisioning::namespace_definition::capture(HANDLE, std::string, bool) ` | function-lines | 41 | 40 |
| [154](../src/provisioning/private/machine_process_windows.cpp#L154) | ` dh::provisioning::namespace_definition::capture(HANDLE, std::string, bool) ` | nesting | 4 | 3 |
| [271](../src/provisioning/private/machine_process_windows.cpp#L271) | ` dh::provisioning::namespace_definition::monitor_installer(HANDLE, HANDLE, HANDLE, Cancellation, MachineInstallResult, bool) ` | complexity | 13 | 10 |
| [271](../src/provisioning/private/machine_process_windows.cpp#L271) | ` dh::provisioning::namespace_definition::monitor_installer(HANDLE, HANDLE, HANDLE, Cancellation, MachineInstallResult, bool) ` | function-lines | 55 | 40 |
| [376](../src/provisioning/private/machine_process_windows.cpp#L376) | ` dh::provisioning::namespace_definition::launch_managed(MachineInstallRecipe, fs::path, Cancellation, std::function<Result<void>()>, ProcessAttributes, HANDLE, HANDLE, HANDLE, Handle) ` | function-lines | 63 | 40 |
| [442](../src/provisioning/private/machine_process_windows.cpp#L442) | ` dh::provisioning::detail::run_machine_installer(MachineInstallRecipe, fs::path, Cancellation, std::function<Result<void>()>) ` | function-lines | 74 | 40 |

### [src/provisioning/private/machine_security_windows.hpp](../src/provisioning/private/machine_security_windows.hpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [70](../src/provisioning/private/machine_security_windows.hpp#L70) | ` dh::provisioning::detail::windows::verify_acl(HANDLE, SE_OBJECT_TYPE, DWORD) ` | complexity | 11 | 10 |
| [70](../src/provisioning/private/machine_security_windows.hpp#L70) | ` dh::provisioning::detail::windows::verify_acl(HANDLE, SE_OBJECT_TYPE, DWORD) ` | function-lines | 49 | 40 |

### [src/provisioning/private/preparation_preview.cpp](../src/provisioning/private/preparation_preview.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/provisioning/private/preparation_preview.cpp#L1) | ` file ` | file-lines | 432 | 300 |
| [25](../src/provisioning/private/preparation_preview.cpp#L25) | ` dh::provisioning::namespace_definition::resolve_staged(environment::RequirementId, environment::Version, StagedDirectory, fs::path, fs::path, Cancellation) ` | function-lines | 50 | 40 |
| [166](../src/provisioning/private/preparation_preview.cpp#L166) | ` dh::provisioning::detail::resolve(environment::RequirementId, environment::Version, fs::path, Grants, Cancellation) ` | function-lines | 55 | 40 |
| [276](../src/provisioning/private/preparation_preview.cpp#L276) | ` dh::provisioning::detail::select_machine_install(MachineComponent, environment::VersionConstraint, MachineInstallPolicy) ` | complexity | 12 | 10 |
| [276](../src/provisioning/private/preparation_preview.cpp#L276) | ` dh::provisioning::detail::select_machine_install(MachineComponent, environment::VersionConstraint, MachineInstallPolicy) ` | function-lines | 87 | 40 |
| [374](../src/provisioning/private/preparation_preview.cpp#L374) | ` dh::provisioning::preview_machine_install(MachineComponent, environment::VersionConstraint, MachineInstallPolicy) ` | function-lines | 57 | 40 |

### [src/provisioning/private/setup.cpp](../src/provisioning/private/setup.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [25](../src/provisioning/private/setup.cpp#L25) | ` dh::provisioning::activate_dependencies(std::span<const PlannedDependency>, std::span<const DependencyInspection>, std::string_view, RootReader, platform::ProcessContext, bool) ` | complexity | 15 | 10 |
| [25](../src/provisioning/private/setup.cpp#L25) | ` dh::provisioning::activate_dependencies(std::span<const PlannedDependency>, std::span<const DependencyInspection>, std::string_view, RootReader, platform::ProcessContext, bool) ` | function-lines | 78 | 40 |
| [104](../src/provisioning/private/setup.cpp#L104) | ` dh::provisioning::prepare_dependencies(std::span<const Action>, RootReader, GrantsReader, std::vector<PreparationRecord>, Cancellation) ` | function-lines | 46 | 40 |

### [src/provisioning/private/setup_host_windows.cpp](../src/provisioning/private/setup_host_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/provisioning/private/setup_host_windows.cpp#L1) | ` file ` | file-lines | 595 | 300 |
| [28](../src/provisioning/private/setup_host_windows.cpp#L28) | ` dh::provisioning::namespace_definition::acquire(fs::path, Cancellation) ` | complexity | 11 | 10 |
| [28](../src/provisioning/private/setup_host_windows.cpp#L28) | ` dh::provisioning::namespace_definition::acquire(fs::path, Cancellation) ` | function-lines | 41 | 40 |
| [124](../src/provisioning/private/setup_host_windows.cpp#L124) | ` dh::provisioning::namespace_definition::remove_private(fs::path) ` | function-lines | 41 | 40 |
| [204](../src/provisioning/private/setup_host_windows.cpp#L204) | ` dh::provisioning::namespace_definition::reclaim_workspace(fs::path) ` | complexity | 12 | 10 |
| [204](../src/provisioning/private/setup_host_windows.cpp#L204) | ` dh::provisioning::namespace_definition::reclaim_workspace(fs::path) ` | function-lines | 61 | 40 |
| [346](../src/provisioning/private/setup_host_windows.cpp#L346) | ` dh::provisioning::namespace_definition::materialize(Action, fs::path, fs::path, Cancellation) ` | function-lines | 46 | 40 |
| [409](../src/provisioning/private/setup_host_windows.cpp#L409) | ` dh::provisioning::reuse_prepared(Action, fs::path, Cancellation) ` | function-lines | 42 | 40 |
| [452](../src/provisioning/private/setup_host_windows.cpp#L452) | ` dh::provisioning::verify_staging(Action, fs::path, Cancellation) ` | function-lines | 43 | 40 |
| [496](../src/provisioning/private/setup_host_windows.cpp#L496) | ` dh::provisioning::install_prepared(Action, fs::path, Cancellation) ` | function-lines | 45 | 40 |
| [542](../src/provisioning/private/setup_host_windows.cpp#L542) | ` dh::provisioning::prepare(Action, fs::path, Grants, Cancellation) ` | function-lines | 53 | 40 |

### [src/provisioning/private/setup_inventory_windows.cpp](../src/provisioning/private/setup_inventory_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/provisioning/private/setup_inventory_windows.cpp#L1) | ` file ` | file-lines | 308 | 300 |
| [105](../src/provisioning/private/setup_inventory_windows.cpp#L105) | ` dh::provisioning::namespace_definition::inspect_entry(fs::directory_entry, fs::path, bool, fs::path, bool, Cancellation) ` | complexity | 15 | 10 |
| [105](../src/provisioning/private/setup_inventory_windows.cpp#L105) | ` dh::provisioning::namespace_definition::inspect_entry(fs::directory_entry, fs::path, bool, fs::path, bool, Cancellation) ` | function-lines | 66 | 40 |
| [172](../src/provisioning/private/setup_inventory_windows.cpp#L172) | ` dh::provisioning::namespace_definition::inspect_tree(fs::path, bool, Cancellation, fs::path, bool, size_t) ` | function-lines | 55 | 40 |

### [tests/provisioning_fixture/private/installer_fixture.cpp](../tests/provisioning_fixture/private/installer_fixture.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [106](../tests/provisioning_fixture/private/installer_fixture.cpp#L106) | ` namespace_definition::run_managed_fixture(int, wchar_t) ` | complexity | 12 | 10 |
| [143](../tests/provisioning_fixture/private/installer_fixture.cpp#L143) | ` namespace_definition::install_restricted_fixture(fs::path) ` | function-lines | 46 | 40 |

### [tests/provisioning_test/private/managed_install_test.cpp](../tests/provisioning_test/private/managed_install_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [29](../tests/provisioning_test/private/managed_install_test.cpp#L29) | ` tests::ManagedProvisioningTests::MachineHandoffRejectsUnplannedPrerequisitesAndStopsOnRestart() ` | function-lines | 45 | 40 |

### [tests/provisioning_test/private/preparation_test.cpp](../tests/provisioning_test/private/preparation_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../tests/provisioning_test/private/preparation_test.cpp#L1) | ` file ` | file-lines | 522 | 300 |
| [250](../tests/provisioning_test/private/preparation_test.cpp#L250) | ` tests::ProvisioningTests::NetFxInstallerSuccessRequiresTheSelectedPinAndRetryReusesUsableSdk() ` | function-lines | 49 | 40 |
| [410](../tests/provisioning_test/private/preparation_test.cpp#L410) | ` tests::ProvisioningTests::ManagedRestartRecordSurvivesAnEarlyRerunOnAnOptInDisposableWorker() ` | complexity | 11 | 10 |
| [410](../tests/provisioning_test/private/preparation_test.cpp#L410) | ` tests::ProvisioningTests::ManagedRestartRecordSurvivesAnEarlyRerunOnAnOptInDisposableWorker() ` | function-lines | 68 | 40 |
| [479](../tests/provisioning_test/private/preparation_test.cpp#L479) | ` tests::ProvisioningTests::IndependentProcessContentionAndAbruptExitRecoverSafely() ` | function-lines | 42 | 40 |

### [tests/provisioning_test/private/staged_setup_test.cpp](../tests/provisioning_test/private/staged_setup_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../tests/provisioning_test/private/staged_setup_test.cpp#L1) | ` file ` | file-lines | 334 | 300 |

### [tests/provisioning_worker_fixture/private/worker_entry.cpp](../tests/provisioning_worker_fixture/private/worker_entry.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [57](../tests/provisioning_worker_fixture/private/worker_entry.cpp#L57) | ` namespace_definition::managed_worker(fs::path, fs::path, wchar_t, wchar_t) ` | function-lines | 95 | 40 |
| [91](../tests/provisioning_worker_fixture/private/worker_entry.cpp#L91) | ` namespace_definition::managed_worker::() -> dh::Result<void> ` | function-lines | 46 | 40 |
| [154](../tests/provisioning_worker_fixture/private/worker_entry.cpp#L154) | ` wmain(int, wchar_t) ` | function-lines | 42 | 40 |


## QA

### [python/qualification/artifacts/qualification_service.py](../python/qualification/artifacts/qualification_service.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/qualification/artifacts/qualification_service.py#L1) | ` file ` | file-lines | 301 | 300 |
| [51](../python/qualification/artifacts/qualification_service.py#L51) | ` decode_upload ` | complexity | 14 | 10 |
| [51](../python/qualification/artifacts/qualification_service.py#L51) | ` decode_upload ` | function-lines | 56 | 40 |
| [216](../python/qualification/artifacts/qualification_service.py#L216) | ` Receiver::store ` | function-lines | 59 | 40 |

### [python/qualification/artifacts/qualify_publication.py](../python/qualification/artifacts/qualify_publication.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/qualification/artifacts/qualify_publication.py#L1) | ` file ` | file-lines | 375 | 300 |
| [41](../python/qualification/artifacts/qualify_publication.py#L41) | ` make_profile ` | function-lines | 49 | 40 |
| [256](../python/qualification/artifacts/qualify_publication.py#L256) | ` main ` | complexity | 13 | 10 |
| [256](../python/qualification/artifacts/qualify_publication.py#L256) | ` main ` | function-lines | 66 | 40 |

### [python/qualification/unreal/package_evidence.py](../python/qualification/unreal/package_evidence.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/qualification/unreal/package_evidence.py#L1) | ` file ` | file-lines | 464 | 300 |
| [42](../python/qualification/unreal/package_evidence.py#L42) | ` list_packages ` | complexity | 12 | 10 |
| [42](../python/qualification/unreal/package_evidence.py#L42) | ` list_packages ` | function-lines | 42 | 40 |
| [113](../python/qualification/unreal/package_evidence.py#L113) | ` expected_packages ` | complexity | 13 | 10 |
| [171](../python/qualification/unreal/package_evidence.py#L171) | ` project ` | function-lines | 48 | 40 |
| [352](../python/qualification/unreal/package_evidence.py#L352) | ` qualify ` | function-lines | 81 | 40 |

### [python/qualification/unreal/package_fixture.py](../python/qualification/unreal/package_fixture.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [45](../python/qualification/unreal/package_fixture.py#L45) | ` startup_roots ` | complexity | 12 | 10 |

### [python/tests/artifact_qualification_checks/test_directory_worker_qualification.py](../python/tests/artifact_qualification_checks/test_directory_worker_qualification.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [110](../python/tests/artifact_qualification_checks/test_directory_worker_qualification.py#L110) | ` test_directory_store_interruption_and_competing_publishers ` | function-lines | 84 | 40 |

### [python/tests/artifacts/test_http_publication.py](../python/tests/artifacts/test_http_publication.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [20](../python/tests/artifacts/test_http_publication.py#L20) | ` test_http_check_requires_an_exact_operator_grant ` | function-lines | 53 | 40 |
| [107](../python/tests/artifacts/test_http_publication.py#L107) | ` studio_handler ` | function-lines | 66 | 40 |
| [115](../python/tests/artifacts/test_http_publication.py#L115) | ` studio_handler::Studio::do_POST ` | function-lines | 56 | 40 |
| [221](../python/tests/artifacts/test_http_publication.py#L221) | ` verify_wire_receipts ` | function-lines | 41 | 40 |

### [python/tests/artifacts/test_verified_zip.py](../python/tests/artifacts/test_verified_zip.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/tests/artifacts/test_verified_zip.py#L1) | ` file ` | file-lines | 311 | 300 |
| [32](../python/tests/artifacts/test_verified_zip.py#L32) | ` test_ms_test_archive_interoperates_with_standard_zip_reader ` | function-lines | 75 | 40 |
| [192](../python/tests/artifacts/test_verified_zip.py#L192) | ` test_ugs_editor_bundle_matches_its_receipt ` | complexity | 11 | 10 |
| [192](../python/tests/artifacts/test_verified_zip.py#L192) | ` test_ugs_editor_bundle_matches_its_receipt ` | function-lines | 69 | 40 |
| [192](../python/tests/artifacts/test_verified_zip.py#L192) | ` test_ugs_editor_bundle_matches_its_receipt ` | nesting | 4 | 3 |
| [263](../python/tests/artifacts/test_verified_zip.py#L263) | ` verify_ugs_receipt_members ` | function-lines | 49 | 40 |

### [python/tests/characterization/test_characterization.py](../python/tests/characterization/test_characterization.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/tests/characterization/test_characterization.py#L1) | ` file ` | file-lines | 381 | 300 |
| [225](../python/tests/characterization/test_characterization.py#L225) | ` test_execution_contract ` | function-lines | 44 | 40 |
| [316](../python/tests/characterization/test_characterization.py#L316) | ` test_directory_receipt ` | function-lines | 66 | 40 |

### [python/tests/characterization/test_characterization_performance.py](../python/tests/characterization/test_characterization_performance.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [37](../python/tests/characterization/test_characterization_performance.py#L37) | ` measure ` | nesting | 4 | 3 |

### [python/tests/cli/test_cli_build_bindings.py](../python/tests/cli/test_cli_build_bindings.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [33](../python/tests/cli/test_cli_build_bindings.py#L33) | ` test_build_request_diagnostics ` | function-lines | 61 | 40 |

### [python/tests/cli/test_cli_content_policy.py](../python/tests/cli/test_cli_content_policy.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [11](../python/tests/cli/test_cli_content_policy.py#L11) | ` test_content_policy_check_plan_and_execution_guard ` | function-lines | 53 | 40 |
| [105](../python/tests/cli/test_cli_content_policy.py#L105) | ` test_invalid_content_policy_reports_source_byte ` | function-lines | 93 | 40 |

### [python/tests/cli/test_cli_directory_binding.py](../python/tests/cli/test_cli_directory_binding.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [135](../python/tests/cli/test_cli_directory_binding.py#L135) | ` test_directory_archive_publication_options ` | function-lines | 51 | 40 |

### [python/tests/cli/test_cli_entry.py](../python/tests/cli/test_cli_entry.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [131](../python/tests/cli/test_cli_entry.py#L131) | ` test_argument_diagnostics ` | function-lines | 43 | 40 |
| [176](../python/tests/cli/test_cli_entry.py#L176) | ` test_explicit_relative_paths_with_spaces ` | function-lines | 49 | 40 |

### [python/tests/cli/test_cli_environment_execution.py](../python/tests/cli/test_cli_environment_execution.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [121](../python/tests/cli/test_cli_environment_execution.py#L121) | ` test_run_uses_same_child_environment_for_prepared_and_missing_worker ` | complexity | 13 | 10 |
| [121](../python/tests/cli/test_cli_environment_execution.py#L121) | ` test_run_uses_same_child_environment_for_prepared_and_missing_worker ` | function-lines | 94 | 40 |

### [python/tests/cli/test_cli_environment_language.py](../python/tests/cli/test_cli_environment_language.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [23](../python/tests/cli/test_cli_environment_language.py#L23) | ` test_invalid_environment_definition_reports_source ` | function-lines | 75 | 40 |

### [python/tests/cli/test_cli_environment_planning.py](../python/tests/cli/test_cli_environment_planning.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/tests/cli/test_cli_environment_planning.py#L1) | ` file ` | file-lines | 388 | 300 |
| [18](../python/tests/cli/test_cli_environment_planning.py#L18) | ` test_workflow_doctor_inspects_only_selected_inherited_dependencies ` | function-lines | 70 | 40 |
| [176](../python/tests/cli/test_cli_environment_planning.py#L176) | ` test_plan_prepares_only_authorized_missing_dependencies ` | function-lines | 80 | 40 |
| [346](../python/tests/cli/test_cli_environment_planning.py#L346) | ` test_plan_previews_pinned_archive_without_touching_worker ` | function-lines | 43 | 40 |

### [python/tests/cli/test_cli_installer.py](../python/tests/cli/test_cli_installer.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [63](../python/tests/cli/test_cli_installer.py#L63) | ` invoke_installer_failure ` | complexity | 11 | 10 |
| [63](../python/tests/cli/test_cli_installer.py#L63) | ` invoke_installer_failure ` | function-lines | 49 | 40 |
| [63](../python/tests/cli/test_cli_installer.py#L63) | ` invoke_installer_failure ` | nesting | 4 | 3 |
| [114](../python/tests/cli/test_cli_installer.py#L114) | ` test_runtime_stops_after_preparation_failure ` | function-lines | 48 | 40 |
| [164](../python/tests/cli/test_cli_installer.py#L164) | ` test_installer_preview_requires_explicit_grant_and_never_launches ` | function-lines | 45 | 40 |

### [python/tests/cli/test_cli_language.py](../python/tests/cli/test_cli_language.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/tests/cli/test_cli_language.py#L1) | ` file ` | file-lines | 422 | 300 |
| [288](../python/tests/cli/test_cli_language.py#L288) | ` test_format_two_declaration_and_reference_anchors ` | function-lines | 62 | 40 |

### [python/tests/cli/test_cli_managed_source_install.py](../python/tests/cli/test_cli_managed_source_install.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/tests/cli/test_cli_managed_source_install.py#L1) | ` file ` | file-lines | 380 | 300 |
| [16](../python/tests/cli/test_cli_managed_source_install.py#L16) | ` prepare_managed_source_policy ` | function-lines | 85 | 40 |
| [130](../python/tests/cli/test_cli_managed_source_install.py#L130) | ` verify_managed_policy_rejections ` | function-lines | 57 | 40 |
| [189](../python/tests/cli/test_cli_managed_source_install.py#L189) | ` verify_satisfied_managed_environment ` | function-lines | 51 | 40 |
| [242](../python/tests/cli/test_cli_managed_source_install.py#L242) | ` test_managed_source_install_policy_is_scoped_and_read_only ` | function-lines | 60 | 40 |
| [304](../python/tests/cli/test_cli_managed_source_install.py#L304) | ` test_managed_source_install_policy_plan_and_reuse ` | function-lines | 77 | 40 |

### [python/tests/cli/test_cli_package_naming.py](../python/tests/cli/test_cli_package_naming.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [15](../python/tests/cli/test_cli_package_naming.py#L15) | ` test_interpolated_package_matches_literal_plan_and_run ` | function-lines | 78 | 40 |
| [95](../python/tests/cli/test_cli_package_naming.py#L95) | ` test_configurable_package_names_follow_product_context_and_inputs ` | function-lines | 67 | 40 |
| [164](../python/tests/cli/test_cli_package_naming.py#L164) | ` test_package_name_binding_errors_precede_run_effects ` | function-lines | 67 | 40 |
| [233](../python/tests/cli/test_cli_package_naming.py#L233) | ` test_unsafe_resolved_package_name_rejected_before_effects ` | function-lines | 44 | 40 |

### [python/tests/cli/test_cli_store_grants.py](../python/tests/cli/test_cli_store_grants.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [143](../python/tests/cli/test_cli_store_grants.py#L143) | ` test_smb_credential_binding_requires_an_exact_operator_grant ` | function-lines | 67 | 40 |

### [python/tests/cli/test_cli_target_discovery.py](../python/tests/cli/test_cli_target_discovery.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [19](../python/tests/cli/test_cli_target_discovery.py#L19) | ` test_plan_and_doctor_keep_exact_build_variants ` | function-lines | 47 | 40 |
| [68](../python/tests/cli/test_cli_target_discovery.py#L68) | ` test_variant_diagnostics_are_shared_and_read_only ` | function-lines | 46 | 40 |
| [116](../python/tests/cli/test_cli_target_discovery.py#L116) | ` test_qualification_targets_use_production_discovery ` | function-lines | 87 | 40 |
| [205](../python/tests/cli/test_cli_target_discovery.py#L205) | ` test_named_program_blocks_unqualified_requests_before_setup ` | complexity | 13 | 10 |
| [205](../python/tests/cli/test_cli_target_discovery.py#L205) | ` test_named_program_blocks_unqualified_requests_before_setup ` | function-lines | 86 | 40 |

### [python/tests/cli/test_cli_typed_parameters.py](../python/tests/cli/test_cli_typed_parameters.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [178](../python/tests/cli/test_cli_typed_parameters.py#L178) | ` test_typed_defaults_report_original_module_or_use_site ` | function-lines | 49 | 40 |
| [229](../python/tests/cli/test_cli_typed_parameters.py#L229) | ` test_typed_workflow_matches_literal_plan_and_runtime_evidence ` | function-lines | 59 | 40 |

### [python/tests/cli/test_cli_unreal_binding.py](../python/tests/cli/test_cli_unreal_binding.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [48](../python/tests/cli/test_cli_unreal_binding.py#L48) | ` test_invalid_selection_reports_offending_token ` | function-lines | 42 | 40 |

### [python/tests/cli/test_cli_unreal_build.py](../python/tests/cli/test_cli_unreal_build.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [19](../python/tests/cli/test_cli_unreal_build.py#L19) | ` test_program_build_uses_ubt_and_launch_receipt ` | function-lines | 54 | 40 |
| [75](../python/tests/cli/test_cli_unreal_build.py#L75) | ` install_source_setup_standins ` | function-lines | 54 | 40 |
| [131](../python/tests/cli/test_cli_unreal_build.py#L131) | ` test_source_package_setup_prepares_tools_before_running ` | function-lines | 54 | 40 |

### [python/tests/cli/test_cli_unreal_execution.py](../python/tests/cli/test_cli_unreal_execution.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/tests/cli/test_cli_unreal_execution.py#L1) | ` file ` | file-lines | 305 | 300 |
| [252](../python/tests/cli/test_cli_unreal_execution.py#L252) | ` test_cancelled_unreal_step_stops_before_packaging ` | function-lines | 54 | 40 |

### [python/tests/cli/test_cli_unreal_packages.py](../python/tests/cli/test_cli_unreal_packages.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [60](../python/tests/cli/test_cli_unreal_packages.py#L60) | ` test_standalone_builds_use_exact_targets_and_report_repeat_outputs ` | function-lines | 64 | 40 |
| [126](../python/tests/cli/test_cli_unreal_packages.py#L126) | ` test_exact_packages_keep_variant_commands_and_outputs_separate ` | function-lines | 55 | 40 |

### [python/tests/cli/test_cli_unreal_source_readiness.py](../python/tests/cli/test_cli_unreal_source_readiness.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [14](../python/tests/cli/test_cli_unreal_source_readiness.py#L14) | ` test_editor_reports_ubt_selected_netfx_sdk_before_effects ` | function-lines | 46 | 40 |
| [115](../python/tests/cli/test_cli_unreal_source_readiness.py#L115) | ` test_source_recipe_inspects_selected_operations_before_editor_exists ` | function-lines | 94 | 40 |
| [211](../python/tests/cli/test_cli_unreal_source_readiness.py#L211) | ` test_source_override_reports_checkout_and_partial_tools ` | function-lines | 60 | 40 |

### [python/tests/cli/test_entry_diagnostic_order.py](../python/tests/cli/test_entry_diagnostic_order.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [7](../python/tests/cli/test_entry_diagnostic_order.py#L7) | ` test_entry_reports_the_first_diagnostic ` | function-lines | 57 | 40 |

### [python/tests/cli/test_input_sources.py](../python/tests/cli/test_input_sources.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/tests/cli/test_input_sources.py#L1) | ` file ` | file-lines | 439 | 300 |
| [47](../python/tests/cli/test_input_sources.py#L47) | ` test_required_inputs_remain_checkable_and_use_existing_package_checks ` | function-lines | 44 | 40 |
| [93](../python/tests/cli/test_input_sources.py#L93) | ` test_trigger_contracts_resolve_the_same_recipe ` | function-lines | 68 | 40 |
| [163](../python/tests/cli/test_input_sources.py#L163) | ` test_secret_runtime_authorizes_only_selected_consumer ` | function-lines | 91 | 40 |

### [python/tests/cli_support/environment_fixtures.py](../python/tests/cli_support/environment_fixtures.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [13](../python/tests/cli_support/environment_fixtures.py#L13) | ` environment_plan_worker ` | function-lines | 67 | 40 |
| [82](../python/tests/cli_support/environment_fixtures.py#L82) | ` make_environment_runtime_worker ` | function-lines | 57 | 40 |

### [python/tests/cli_support/unreal_fixtures.py](../python/tests/cli_support/unreal_fixtures.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [16](../python/tests/cli_support/unreal_fixtures.py#L16) | ` build_variant_fixture ` | function-lines | 68 | 40 |

### [python/tests/provisioning/test_perforce_publication.py](../python/tests/provisioning/test_perforce_publication.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/tests/provisioning/test_perforce_publication.py#L1) | ` file ` | file-lines | 510 | 300 |
| [92](../python/tests/provisioning/test_perforce_publication.py#L92) | ` test_ugs_config_cli_proposes_and_exclusively_writes ` | function-lines | 49 | 40 |
| [143](../python/tests/provisioning/test_perforce_publication.py#L143) | ` test_ugs_update_selects_resume_only_with_both_inputs ` | function-lines | 80 | 40 |
| [225](../python/tests/provisioning/test_perforce_publication.py#L225) | ` prepare_publisher ` | function-lines | 85 | 40 |
| [312](../python/tests/provisioning/test_perforce_publication.py#L312) | ` verify_publisher_access ` | function-lines | 43 | 40 |
| [357](../python/tests/provisioning/test_perforce_publication.py#L357) | ` test_native_perforce_publication ` | function-lines | 52 | 40 |
| [411](../python/tests/provisioning/test_perforce_publication.py#L411) | ` test_ugs_studio_source_and_unrelated_changes ` | function-lines | 100 | 40 |

### [python/tests/provisioning/test_perforce_source.py](../python/tests/provisioning/test_perforce_source.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/tests/provisioning/test_perforce_source.py#L1) | ` file ` | file-lines | 590 | 300 |
| [85](../python/tests/provisioning/test_perforce_source.py#L85) | ` server ` | function-lines | 92 | 40 |
| [220](../python/tests/provisioning/test_perforce_source.py#L220) | ` verify_project_source ` | function-lines | 61 | 40 |
| [283](../python/tests/provisioning/test_perforce_source.py#L283) | ` verify_editor_source ` | function-lines | 57 | 40 |
| [342](../python/tests/provisioning/test_perforce_source.py#L342) | ` verify_supplemental_import ` | function-lines | 64 | 40 |
| [408](../python/tests/provisioning/test_perforce_source.py#L408) | ` submitted_source_fixture ` | function-lines | 75 | 40 |
| [485](../python/tests/provisioning/test_perforce_source.py#L485) | ` source_command_fixture ` | function-lines | 43 | 40 |
| [530](../python/tests/provisioning/test_perforce_source.py#L530) | ` test_perforce_plan_and_engine_attestation ` | function-lines | 61 | 40 |

### [python/tests/provisioning/test_secret_worker.py](../python/tests/provisioning/test_secret_worker.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [97](../python/tests/provisioning/test_secret_worker.py#L97) | ` test_aws_uses_only_workload_credentials_and_a_pinned_text_read ` | function-lines | 48 | 40 |

### [python/tests/unreal_qualification_checks/launcher_builds.py](../python/tests/unreal_qualification_checks/launcher_builds.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [40](../python/tests/unreal_qualification_checks/launcher_builds.py#L40) | ` build_tool_preflight ` | function-lines | 52 | 40 |

### [python/tests/unreal_qualification_checks/source_evidence.py](../python/tests/unreal_qualification_checks/source_evidence.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [150](../python/tests/unreal_qualification_checks/source_evidence.py#L150) | ` qualify_source_target ` | function-lines | 44 | 40 |

### [python/tests/unreal_qualification_checks/strict_evidence.py](../python/tests/unreal_qualification_checks/strict_evidence.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [46](../python/tests/unreal_qualification_checks/strict_evidence.py#L46) | ` verify_ue59_tools ` | function-lines | 47 | 40 |
| [95](../python/tests/unreal_qualification_checks/strict_evidence.py#L95) | ` verify_ue59_inventory ` | complexity | 14 | 10 |
| [95](../python/tests/unreal_qualification_checks/strict_evidence.py#L95) | ` verify_ue59_inventory ` | function-lines | 54 | 40 |

### [python/tests/unreal_qualification_checks/test_typed_qa_qualification.py](../python/tests/unreal_qualification_checks/test_typed_qa_qualification.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/tests/unreal_qualification_checks/test_typed_qa_qualification.py#L1) | ` file ` | file-lines | 457 | 300 |
| [90](../python/tests/unreal_qualification_checks/test_typed_qa_qualification.py#L90) | ` worker_command ` | complexity | 12 | 10 |
| [90](../python/tests/unreal_qualification_checks/test_typed_qa_qualification.py#L90) | ` worker_command ` | function-lines | 63 | 40 |
| [215](../python/tests/unreal_qualification_checks/test_typed_qa_qualification.py#L215) | ` verify_package_reports ` | function-lines | 46 | 40 |
| [263](../python/tests/unreal_qualification_checks/test_typed_qa_qualification.py#L263) | ` verify_result ` | function-lines | 75 | 40 |
| [340](../python/tests/unreal_qualification_checks/test_typed_qa_qualification.py#L340) | ` test_typed_harbor_qa_worker ` | function-lines | 66 | 40 |
| [408](../python/tests/unreal_qualification_checks/test_typed_qa_qualification.py#L408) | ` test_worker_preserves_preflight_failure_without_starting_run ` | function-lines | 50 | 40 |

### [python/tests/unreal_qualification_checks/test_unreal_container_qualification.py](../python/tests/unreal_qualification_checks/test_unreal_container_qualification.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [29](../python/tests/unreal_qualification_checks/test_unreal_container_qualification.py#L29) | ` test_ue59_selected_container_inventory ` | function-lines | 76 | 40 |

### [python/tests/unreal_qualification_checks/test_unreal_content_qualification.py](../python/tests/unreal_qualification_checks/test_unreal_content_qualification.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [28](../python/tests/unreal_qualification_checks/test_unreal_content_qualification.py#L28) | ` prepare_content_enforcement ` | function-lines | 45 | 40 |
| [75](../python/tests/unreal_qualification_checks/test_unreal_content_qualification.py#L75) | ` verify_content_policy_warnings ` | function-lines | 85 | 40 |
| [162](../python/tests/unreal_qualification_checks/test_unreal_content_qualification.py#L162) | ` test_ue59_packaged_content_enforcement ` | function-lines | 82 | 40 |

### [python/tests/unreal_qualification_checks/test_unreal_environment_cli.py](../python/tests/unreal_qualification_checks/test_unreal_environment_cli.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [80](../python/tests/unreal_qualification_checks/test_unreal_environment_cli.py#L80) | ` stage_launcher_environment ` | function-lines | 50 | 40 |
| [132](../python/tests/unreal_qualification_checks/test_unreal_environment_cli.py#L132) | ` prepare_launcher_environment ` | function-lines | 78 | 40 |
| [212](../python/tests/unreal_qualification_checks/test_unreal_environment_cli.py#L212) | ` test_win64_environment_through_cli ` | complexity | 15 | 10 |
| [212](../python/tests/unreal_qualification_checks/test_unreal_environment_cli.py#L212) | ` test_win64_environment_through_cli ` | function-lines | 78 | 40 |

### [python/tests/unreal_qualification_checks/test_unreal_launcher.py](../python/tests/unreal_qualification_checks/test_unreal_launcher.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [60](../python/tests/unreal_qualification_checks/test_unreal_launcher.py#L60) | ` test_harbor_game_on_launcher ` | function-lines | 89 | 40 |
| [151](../python/tests/unreal_qualification_checks/test_unreal_launcher.py#L151) | ` test_harbor_shipping_on_launcher_final ` | function-lines | 62 | 40 |
| [215](../python/tests/unreal_qualification_checks/test_unreal_launcher.py#L215) | ` test_named_harbor_target_on_launcher ` | function-lines | 44 | 40 |

### [python/tests/unreal_qualification_checks/test_unreal_scene_cli.py](../python/tests/unreal_qualification_checks/test_unreal_scene_cli.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/tests/unreal_qualification_checks/test_unreal_scene_cli.py#L1) | ` file ` | file-lines | 561 | 300 |
| [48](../python/tests/unreal_qualification_checks/test_unreal_scene_cli.py#L48) | ` prepare_launcher_scene_project ` | function-lines | 100 | 40 |
| [150](../python/tests/unreal_qualification_checks/test_unreal_scene_cli.py#L150) | ` configure_scene_publication ` | function-lines | 68 | 40 |
| [220](../python/tests/unreal_qualification_checks/test_unreal_scene_cli.py#L220) | ` verify_scene_cli_plan_and_guards ` | function-lines | 73 | 40 |
| [295](../python/tests/unreal_qualification_checks/test_unreal_scene_cli.py#L295) | ` verify_published_scene ` | function-lines | 47 | 40 |
| [344](../python/tests/unreal_qualification_checks/test_unreal_scene_cli.py#L344) | ` verify_scene_export ` | function-lines | 47 | 40 |
| [344](../python/tests/unreal_qualification_checks/test_unreal_scene_cli.py#L344) | ` verify_scene_export ` | nesting | 4 | 3 |
| [393](../python/tests/unreal_qualification_checks/test_unreal_scene_cli.py#L393) | ` verify_scene_native_evidence ` | complexity | 13 | 10 |
| [393](../python/tests/unreal_qualification_checks/test_unreal_scene_cli.py#L393) | ` verify_scene_native_evidence ` | function-lines | 48 | 40 |
| [485](../python/tests/unreal_qualification_checks/test_unreal_scene_cli.py#L485) | ` test_win64_scene_inventory_through_cli ` | function-lines | 77 | 40 |

### [python/tests/unreal_qualification_checks/test_unreal_source_package.py](../python/tests/unreal_qualification_checks/test_unreal_source_package.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/tests/unreal_qualification_checks/test_unreal_source_package.py#L1) | ` file ` | file-lines | 388 | 300 |
| [79](../python/tests/unreal_qualification_checks/test_unreal_source_package.py#L79) | ` attest_source_package_toolchain ` | complexity | 13 | 10 |
| [79](../python/tests/unreal_qualification_checks/test_unreal_source_package.py#L79) | ` attest_source_package_toolchain ` | function-lines | 71 | 40 |
| [79](../python/tests/unreal_qualification_checks/test_unreal_source_package.py#L79) | ` attest_source_package_toolchain ` | nesting | 4 | 3 |
| [152](../python/tests/unreal_qualification_checks/test_unreal_source_package.py#L152) | ` prepare_source_editor ` | function-lines | 46 | 40 |
| [303](../python/tests/unreal_qualification_checks/test_unreal_source_package.py#L303) | ` qualify_source_package ` | function-lines | 77 | 40 |

### [python/tests/unreal_qualification_checks/test_unreal_strict_qualification.py](../python/tests/unreal_qualification_checks/test_unreal_strict_qualification.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/tests/unreal_qualification_checks/test_unreal_strict_qualification.py#L1) | ` file ` | file-lines | 317 | 300 |
| [122](../python/tests/unreal_qualification_checks/test_unreal_strict_qualification.py#L122) | ` verify_final_harbor_drops ` | complexity | 11 | 10 |
| [122](../python/tests/unreal_qualification_checks/test_unreal_strict_qualification.py#L122) | ` verify_final_harbor_drops ` | function-lines | 59 | 40 |
| [183](../python/tests/unreal_qualification_checks/test_unreal_strict_qualification.py#L183) | ` test_harbor_strict_ue59_final ` | function-lines | 62 | 40 |
| [247](../python/tests/unreal_qualification_checks/test_unreal_strict_qualification.py#L247) | ` test_ue59_final_rejects_mixed_tools_and_unsupported_identity ` | function-lines | 71 | 40 |

### [tests/synthetic_engine_test/private/synthetic_engine.cpp](../tests/synthetic_engine_test/private/synthetic_engine.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../tests/synthetic_engine_test/private/synthetic_engine.cpp#L1) | ` file ` | file-lines | 317 | 300 |
| [190](../tests/synthetic_engine_test/private/synthetic_engine.cpp#L190) | ` dh::conformance::SyntheticEngine::lower(engine::LowerRequest) ` | function-lines | 58 | 40 |


## Release

### [python/release/changelog.py](../python/release/changelog.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [48](../python/release/changelog.py#L48) | ` parse_sections ` | complexity | 14 | 10 |
| [107](../python/release/changelog.py#L107) | ` release_notes ` | complexity | 12 | 10 |

### [python/release/package_release.py](../python/release/package_release.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [29](../python/release/package_release.py#L29) | ` write_tar ` | nesting | 4 | 3 |

### [python/release/publish_release.py](../python/release/publish_release.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [62](../python/release/publish_release.py#L62) | ` publish ` | function-lines | 45 | 40 |

### [python/tests/release_checks/test_release.py](../python/tests/release_checks/test_release.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../python/tests/release_checks/test_release.py#L1) | ` file ` | file-lines | 347 | 300 |
| [81](../python/tests/release_checks/test_release.py#L81) | ` test_unchanged_version_follows_changed_paths ` | function-lines | 45 | 40 |
| [300](../python/tests/release_checks/test_release.py#L300) | ` test_fresh_release_is_staged_and_verified_before_publish ` | function-lines | 48 | 40 |

### [python/tests/release_checks/test_release_packages.py](../python/tests/release_checks/test_release_packages.py)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [10](../python/tests/release_checks/test_release_packages.py#L10) | ` test_packages_include_tested_bytes_and_notices_and_are_repeatable ` | function-lines | 45 | 40 |


## Source

### [src/git/private/repository_metadata.cpp](../src/git/private/repository_metadata.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [131](../src/git/private/repository_metadata.cpp#L131) | ` dh::source_control::git_detail::repository(fs::path) ` | complexity | 12 | 10 |
| [131](../src/git/private/repository_metadata.cpp#L131) | ` dh::source_control::git_detail::repository(fs::path) ` | function-lines | 60 | 40 |
| [192](../src/git/private/repository_metadata.cpp#L192) | ` dh::source_control::git_head_revision(fs::path) ` | complexity | 14 | 10 |
| [192](../src/git/private/repository_metadata.cpp#L192) | ` dh::source_control::git_head_revision(fs::path) ` | function-lines | 62 | 40 |

### [src/git/private/workspace.cpp](../src/git/private/workspace.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/git/private/workspace.cpp#L1) | ` file ` | file-lines | 570 | 300 |
| [97](../src/git/private/workspace.cpp#L97) | ` dh::source_control::namespace_definition::inspect_submodule(GitStatusQuery, std::string_view, std::string_view) ` | complexity | 12 | 10 |
| [97](../src/git/private/workspace.cpp#L97) | ` dh::source_control::namespace_definition::inspect_submodule(GitStatusQuery, std::string_view, std::string_view) ` | function-lines | 54 | 40 |
| [190](../src/git/private/workspace.cpp#L190) | ` dh::source_control::namespace_definition::populate_scratch(fs::path, GitStatusQuery) ` | function-lines | 49 | 40 |
| [240](../src/git/private/workspace.cpp#L240) | ` dh::source_control::namespace_definition::observation_context(fs::path, GitStatusQuery) ` | function-lines | 42 | 40 |
| [309](../src/git/private/workspace.cpp#L309) | ` dh::source_control::namespace_definition::worktree(GitStatusQuery, fs::path, platform::ProcessContext, std::vector<std::string>, std::set<std::string>) ` | function-lines | 48 | 40 |
| [358](../src/git/private/workspace.cpp#L358) | ` dh::source_control::namespace_definition::observe(GitStatusQuery, fs::path) ` | function-lines | 54 | 40 |
| [491](../src/git/private/workspace.cpp#L491) | ` dh::source_control::namespace_definition::observe_workspace(fs::path, fs::path, std::string_view) ` | function-lines | 51 | 40 |

### [src/git/private/workspace_inputs.cpp](../src/git/private/workspace_inputs.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/git/private/workspace_inputs.cpp#L1) | ` file ` | file-lines | 436 | 300 |
| [33](../src/git/private/workspace_inputs.cpp#L33) | ` dh::source_control::git_detail::reserve_observation_directory(fs::path) ` | function-lines | 45 | 40 |
| [272](../src/git/private/workspace_inputs.cpp#L272) | ` dh::source_control::git_detail::inspect_options(fs::path, std::vector<std::string_view>, fs::path, std::vector<std::string>) ` | complexity | 14 | 10 |
| [272](../src/git/private/workspace_inputs.cpp#L272) | ` dh::source_control::git_detail::inspect_options(fs::path, std::vector<std::string_view>, fs::path, std::vector<std::string>) ` | function-lines | 48 | 40 |
| [360](../src/git/private/workspace_inputs.cpp#L360) | ` dh::source_control::git_detail::verify_attributes(fs::path, fs::path, platform::ProcessContext, std::vector<std::string>, std::set<std::string>, std::vector<std::string_view>) ` | function-lines | 76 | 40 |

### [src/perforce/private/archive_publication.cpp](../src/perforce/private/archive_publication.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [12](../src/perforce/private/archive_publication.cpp#L12) | ` dh::source_control::namespace_definition::authorized_root(std::string_view) ` | complexity | 11 | 10 |
| [12](../src/perforce/private/archive_publication.cpp#L12) | ` dh::source_control::namespace_definition::authorized_root(std::string_view) ` | function-lines | 45 | 40 |

### [src/perforce/private/archive_publication_windows.cpp](../src/perforce/private/archive_publication_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/perforce/private/archive_publication_windows.cpp#L1) | ` file ` | file-lines | 533 | 300 |
| [20](../src/perforce/private/archive_publication_windows.cpp#L20) | ` dh::source_control::detail::parse_archive_description(std::string_view) ` | complexity | 13 | 10 |
| [20](../src/perforce/private/archive_publication_windows.cpp#L20) | ` dh::source_control::detail::parse_archive_description(std::string_view) ` | function-lines | 46 | 40 |
| [71](../src/perforce/private/archive_publication_windows.cpp#L71) | ` dh::source_control::namespace_definition::archive_head(Client, std::string) ` | complexity | 15 | 10 |
| [71](../src/perforce/private/archive_publication_windows.cpp#L71) | ` dh::source_control::namespace_definition::archive_head(Client, std::string) ` | function-lines | 48 | 40 |
| [120](../src/perforce/private/archive_publication_windows.cpp#L120) | ` dh::source_control::namespace_definition::committed(Client, std::string, Head) ` | complexity | 11 | 10 |
| [161](../src/perforce/private/archive_publication_windows.cpp#L161) | ` dh::source_control::namespace_definition::read_archive(Client, std::string, Head, fs::path, std::function<dh::Result<void>()>) ` | function-lines | 45 | 40 |
| [237](../src/perforce/private/archive_publication_windows.cpp#L237) | ` dh::source_control::namespace_definition::verify_legacy_migration(Client, Head, artifacts::FileEvidence, artifacts::ArchiveVersion) ` | function-lines | 53 | 40 |
| [291](../src/perforce/private/archive_publication_windows.cpp#L291) | ` dh::source_control::namespace_definition::verify_prior_archive(Client, std::string, Head, artifacts::ArchiveVersion, fs::path, std::function<dh::Result<void>()>) ` | function-lines | 50 | 40 |
| [344](../src/perforce/private/archive_publication_windows.cpp#L344) | ` dh::source_control::submit_archive(Client, std::string, std::optional<Head>, PendingArchive, fs::path, std::function<dh::Result<void>()>) ` | complexity | 13 | 10 |
| [344](../src/perforce/private/archive_publication_windows.cpp#L344) | ` dh::source_control::submit_archive(Client, std::string, std::optional<Head>, PendingArchive, fs::path, std::function<dh::Result<void>()>) ` | function-lines | 80 | 40 |
| [453](../src/perforce/private/archive_publication_windows.cpp#L453) | ` dh::source_control::detail::publish_bound_archive(Client, std::string, fs::path, ArchiveEvidence, fs::path, std::function<Result<void>()>) ` | function-lines | 60 | 40 |

### [src/perforce/private/client.cpp](../src/perforce/private/client.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [44](../src/perforce/private/client.cpp#L44) | ` dh::source_control::detail::in_workspace(fs::path) ` | function-lines | 47 | 40 |

### [src/perforce/private/client_binding_windows.cpp](../src/perforce/private/client_binding_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/perforce/private/client_binding_windows.cpp#L1) | ` file ` | file-lines | 374 | 300 |
| [9](../src/perforce/private/client_binding_windows.cpp#L9) | ` dh::source_control::detail::validate_endpoint(std::string) ` | complexity | 13 | 10 |
| [61](../src/perforce/private/client_binding_windows.cpp#L61) | ` dh::source_control::detail::overlaps_source(Client, fs::path) ` | complexity | 13 | 10 |
| [61](../src/perforce/private/client_binding_windows.cpp#L61) | ` dh::source_control::detail::overlaps_source(Client, fs::path) ` | function-lines | 82 | 40 |
| [161](../src/perforce/private/client_binding_windows.cpp#L161) | ` dh::source_control::detail::Client::configure_process(std::string_view) ` | complexity | 14 | 10 |
| [161](../src/perforce/private/client_binding_windows.cpp#L161) | ` dh::source_control::detail::Client::configure_process(std::string_view) ` | function-lines | 87 | 40 |
| [277](../src/perforce/private/client_binding_windows.cpp#L277) | ` dh::source_control::detail::bind_client(Client, std::string_view) ` | complexity | 14 | 10 |
| [277](../src/perforce/private/client_binding_windows.cpp#L277) | ` dh::source_control::detail::bind_client(Client, std::string_view) ` | function-lines | 83 | 40 |

### [src/perforce/private/client_windows.cpp](../src/perforce/private/client_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/perforce/private/client_windows.cpp#L1) | ` file ` | file-lines | 560 | 300 |
| [107](../src/perforce/private/client_windows.cpp#L107) | ` dh::source_control::detail::external_file(fs::path, std::string_view) ` | function-lines | 42 | 40 |
| [215](../src/perforce/private/client_windows.cpp#L215) | ` dh::source_control::detail::require_read_scope(Client, Scope) ` | complexity | 13 | 10 |
| [329](../src/perforce/private/client_windows.cpp#L329) | ` dh::source_control::detail::Client::validate_source(Row, Row) ` | complexity | 14 | 10 |
| [416](../src/perforce/private/client_windows.cpp#L416) | ` dh::source_control::detail::Client::validate_publisher(Row, Row, std::string_view) ` | complexity | 14 | 10 |
| [416](../src/perforce/private/client_windows.cpp#L416) | ` dh::source_control::detail::Client::validate_publisher(Row, Row, std::string_view) ` | function-lines | 48 | 40 |
| [465](../src/perforce/private/client_windows.cpp#L465) | ` dh::source_control::detail::unexpected_write(std::string_view, std::string_view, std::string_view, std::set<std::string, std::less<>>, bool) ` | complexity | 11 | 10 |
| [513](../src/perforce/private/client_windows.cpp#L513) | ` dh::source_control::detail::Client::validate_publisher_mapping(std::string_view, std::string, std::string_view) ` | function-lines | 45 | 40 |

### [src/perforce/private/editor_source_windows.cpp](../src/perforce/private/editor_source_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/perforce/private/editor_source_windows.cpp#L1) | ` file ` | file-lines | 316 | 300 |
| [43](../src/perforce/private/editor_source_windows.cpp#L43) | ` dh::source_control::namespace_definition::verified_ugs_change(Client, fs::path, Scope, Revisions, std::vector<std::string>, Snapshot) ` | complexity | 15 | 10 |
| [43](../src/perforce/private/editor_source_windows.cpp#L43) | ` dh::source_control::namespace_definition::verified_ugs_change(Client, fs::path, Scope, Revisions, std::vector<std::string>, Snapshot) ` | function-lines | 76 | 40 |
| [187](../src/perforce/private/editor_source_windows.cpp#L187) | ` dh::source_control::namespace_definition::qualify_editor_source(Client, fs::path, Scope, Revisions, Snapshot, GitRevisionView) ` | complexity | 13 | 10 |
| [187](../src/perforce/private/editor_source_windows.cpp#L187) | ` dh::source_control::namespace_definition::qualify_editor_source(Client, fs::path, Scope, Revisions, Snapshot, GitRevisionView) ` | function-lines | 81 | 40 |
| [271](../src/perforce/private/editor_source_windows.cpp#L271) | ` dh::source_control::inspect_ugs_source(fs::path, fs::path, GitRevisionView) ` | function-lines | 45 | 40 |

### [src/perforce/private/engine_import_windows.cpp](../src/perforce/private/engine_import_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/perforce/private/engine_import_windows.cpp#L1) | ` file ` | file-lines | 417 | 300 |
| [12](../src/perforce/private/engine_import_windows.cpp#L12) | ` dh::source_control::detail::load_import(Client) ` | complexity | 13 | 10 |
| [12](../src/perforce/private/engine_import_windows.cpp#L12) | ` dh::source_control::detail::load_import(Client) ` | function-lines | 60 | 40 |
| [105](../src/perforce/private/engine_import_windows.cpp#L105) | ` dh::source_control::detail::read_import_row(std::string_view, bool, std::int64_t) ` | complexity | 12 | 10 |
| [105](../src/perforce/private/engine_import_windows.cpp#L105) | ` dh::source_control::detail::read_import_row(std::string_view, bool, std::int64_t) ` | function-lines | 41 | 40 |
| [188](../src/perforce/private/engine_import_windows.cpp#L188) | ` dh::source_control::detail::verify_import_row(ImportRow, std::string_view, fs::path, Scope, Revisions, fs::path, std::function<dh::Result<void>()>) ` | complexity | 15 | 10 |
| [188](../src/perforce/private/engine_import_windows.cpp#L188) | ` dh::source_control::detail::verify_import_row(ImportRow, std::string_view, fs::path, Scope, Revisions, fs::path, std::function<dh::Result<void>()>) ` | function-lines | 53 | 40 |
| [242](../src/perforce/private/engine_import_windows.cpp#L242) | ` dh::source_control::detail::check_import(ImportManifest, Client, fs::path, Scope, Revisions, std::int64_t, GitRevisionView, fs::path, std::function<dh::Result<void>()>) ` | function-lines | 44 | 40 |
| [317](../src/perforce/private/engine_import_windows.cpp#L317) | ` dh::source_control::inspect_perforce_engine(fs::path, GitRevisionView) ` | complexity | 15 | 10 |
| [317](../src/perforce/private/engine_import_windows.cpp#L317) | ` dh::source_control::inspect_perforce_engine(fs::path, GitRevisionView) ` | function-lines | 100 | 40 |

### [src/perforce/private/provider_detail.hpp](../src/perforce/private/provider_detail.hpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [131](../src/perforce/private/provider_detail.hpp#L131) | ` dh::source_control::detail::Client::read(std::vector<std::string>, std::initializer_list<std::string_view>, bool, size_t) ` | complexity | 11 | 10 |
| [131](../src/perforce/private/provider_detail.hpp#L131) | ` dh::source_control::detail::Client::read(std::vector<std::string>, std::initializer_list<std::string_view>, bool, size_t) ` | function-lines | 42 | 40 |

### [src/perforce/private/publication_pending_windows.cpp](../src/perforce/private/publication_pending_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/perforce/private/publication_pending_windows.cpp#L1) | ` file ` | file-lines | 336 | 300 |
| [59](../src/perforce/private/publication_pending_windows.cpp#L59) | ` dh::source_control::detail::open_pending(Client, std::string, fs::path) ` | complexity | 11 | 10 |
| [59](../src/perforce/private/publication_pending_windows.cpp#L59) | ` dh::source_control::detail::open_pending(Client, std::string, fs::path) ` | function-lines | 67 | 40 |
| [127](../src/perforce/private/publication_pending_windows.cpp#L127) | ` dh::source_control::detail::stage_pending(Client, std::string, fs::path, fs::path, std::optional<Head>, ArchiveEvidence, fs::path, std::function<dh::Result<void>()>) ` | function-lines | 63 | 40 |
| [254](../src/perforce/private/publication_pending_windows.cpp#L254) | ` dh::source_control::detail::prepare_submit(Client, std::string, fs::path, fs::path, std::optional<Head>, ArchiveEvidence, fs::path, std::function<dh::Result<void>()>) ` | complexity | 12 | 10 |
| [254](../src/perforce/private/publication_pending_windows.cpp#L254) | ` dh::source_control::detail::prepare_submit(Client, std::string, fs::path, fs::path, std::optional<Head>, ArchiveEvidence, fs::path, std::function<dh::Result<void>()>) ` | function-lines | 81 | 40 |

### [src/perforce/private/snapshot.cpp](../src/perforce/private/snapshot.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [9](../src/perforce/private/snapshot.cpp#L9) | ` dh::source_control::perforce_selected(fs::path, bool, bool) ` | complexity | 14 | 10 |

### [src/perforce/private/snapshot_windows.cpp](../src/perforce/private/snapshot_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/perforce/private/snapshot_windows.cpp#L1) | ` file ` | file-lines | 482 | 300 |
| [14](../src/perforce/private/snapshot_windows.cpp#L14) | ` dh::source_control::detail::synced(Client, Scope, bool) ` | function-lines | 48 | 40 |
| [104](../src/perforce/private/snapshot_windows.cpp#L104) | ` dh::source_control::detail::dirty(Client, Scope, std::vector<std::string>) ` | function-lines | 56 | 40 |
| [242](../src/perforce/private/snapshot_windows.cpp#L242) | ` dh::source_control::detail::has_unsupported_ugs_settings(fs::path) ` | complexity | 15 | 10 |
| [242](../src/perforce/private/snapshot_windows.cpp#L242) | ` dh::source_control::detail::has_unsupported_ugs_settings(fs::path) ` | function-lines | 53 | 40 |
| [300](../src/perforce/private/snapshot_windows.cpp#L300) | ` dh::source_control::project_submitted_change(Client, Scope, Revisions) ` | function-lines | 47 | 40 |
| [348](../src/perforce/private/snapshot_windows.cpp#L348) | ` dh::source_control::qualify_project(Client, Scope, Revisions) ` | function-lines | 56 | 40 |
| [405](../src/perforce/private/snapshot_windows.cpp#L405) | ` dh::source_control::project_snapshot(fs::path) ` | function-lines | 65 | 40 |

### [src/perforce/private/tagged_response.cpp](../src/perforce/private/tagged_response.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [82](../src/perforce/private/tagged_response.cpp#L82) | ` dh::source_control::detail::parse_response(std::string_view, std::span<const std::string_view>, bool) ` | complexity | 13 | 10 |
| [82](../src/perforce/private/tagged_response.cpp#L82) | ` dh::source_control::detail::parse_response(std::string_view, std::span<const std::string_view>, bool) ` | function-lines | 62 | 40 |

### [src/perforce/private/ugs_application_windows.cpp](../src/perforce/private/ugs_application_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/perforce/private/ugs_application_windows.cpp#L1) | ` file ` | file-lines | 450 | 300 |
| [79](../src/perforce/private/ugs_application_windows.cpp#L79) | ` dh::source_control::namespace_definition::materialize_ugs_overlay(fs::path, Scope, Revisions, fs::path, std::function<dh::Result<void>()>) ` | complexity | 14 | 10 |
| [79](../src/perforce/private/ugs_application_windows.cpp#L79) | ` dh::source_control::namespace_definition::materialize_ugs_overlay(fs::path, Scope, Revisions, fs::path, std::function<dh::Result<void>()>) ` | function-lines | 90 | 40 |
| [198](../src/perforce/private/ugs_application_windows.cpp#L198) | ` dh::source_control::materialize_engine(Client, fs::path, GitRevisionView, fs::path, std::function<dh::Result<void>()>) ` | function-lines | 57 | 40 |
| [256](../src/perforce/private/ugs_application_windows.cpp#L256) | ` dh::source_control::recheck_application(Client, ApplicationEngine, Scope, Revisions, std::int64_t, std::string_view, std::vector<std::string>, bool) ` | function-lines | 51 | 40 |
| [308](../src/perforce/private/ugs_application_windows.cpp#L308) | ` dh::source_control::verify_application(Client, fs::path, fs::path, std::function<dh::Result<void>()>, ApplicationEngine, std::string_view, bool) ` | complexity | 11 | 10 |
| [308](../src/perforce/private/ugs_application_windows.cpp#L308) | ` dh::source_control::verify_application(Client, fs::path, fs::path, std::function<dh::Result<void>()>, ApplicationEngine, std::string_view, bool) ` | function-lines | 68 | 40 |
| [407](../src/perforce/private/ugs_application_windows.cpp#L407) | ` dh::source_control::materialize_ugs_application(fs::path, GitRevisionView, fs::path, std::function<dh::Result<void>()>) ` | function-lines | 42 | 40 |

### [tests/perforce_test/private/source_and_publication_test.cpp](../tests/perforce_test/private/source_and_publication_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../tests/perforce_test/private/source_and_publication_test.cpp#L1) | ` file ` | file-lines | 320 | 300 |


## Storage

### [src/directory/private/archive_delivery_windows.cpp](../src/directory/private/archive_delivery_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/directory/private/archive_delivery_windows.cpp#L1) | ` file ` | file-lines | 540 | 300 |
| [79](../src/directory/private/archive_delivery_windows.cpp#L79) | ` dh::artifacts::namespace_definition::stage_archive(fs::path, fs::path, File, ZipExport, fs::path, ArchiveDropReceipt, bool, std::string_view, std::function<Result<void>()>) ` | complexity | 12 | 10 |
| [79](../src/directory/private/archive_delivery_windows.cpp#L79) | ` dh::artifacts::namespace_definition::stage_archive(fs::path, fs::path, File, ZipExport, fs::path, ArchiveDropReceipt, bool, std::string_view, std::function<Result<void>()>) ` | function-lines | 68 | 40 |
| [166](../src/directory/private/archive_delivery_windows.cpp#L166) | ` dh::artifacts::namespace_definition::publication_filename(ZipExport, fs::path, fs::path, std::string_view) ` | function-lines | 44 | 40 |
| [233](../src/directory/private/archive_delivery_windows.cpp#L233) | ` dh::artifacts::namespace_definition::promote_latest(bool, std::optional<std::string>, fs::path, bool, fs::path, std::string, std::function<Result<void>()>) ` | complexity | 11 | 10 |
| [233](../src/directory/private/archive_delivery_windows.cpp#L233) | ` dh::artifacts::namespace_definition::promote_latest(bool, std::optional<std::string>, fs::path, bool, fs::path, std::string, std::function<Result<void>()>) ` | function-lines | 44 | 40 |
| [233](../src/directory/private/archive_delivery_windows.cpp#L233) | ` dh::artifacts::namespace_definition::promote_latest(bool, std::optional<std::string>, fs::path, bool, fs::path, std::string, std::function<Result<void>()>) ` | nesting | 4 | 3 |
| [286](../src/directory/private/archive_delivery_windows.cpp#L286) | ` dh::artifacts::namespace_definition::prepare_archive_store(fs::path, std::function<Result<void>()>) ` | function-lines | 44 | 40 |
| [331](../src/directory/private/archive_delivery_windows.cpp#L331) | ` dh::artifacts::namespace_definition::stage_or_verify_archive(bool, std::optional<File>, fs::path, fs::path, fs::path, ZipExport, fs::path, ArchiveDropReceipt, ArchivePublication, bool, std::function<Result<void>()>) ` | function-lines | 50 | 40 |
| [382](../src/directory/private/archive_delivery_windows.cpp#L382) | ` dh::artifacts::namespace_definition::deliver_archive(fs::path, ArchiveStore, ArchiveDropReceipt, ZipExport, fs::path, ArchivePublication, std::function<Result<void>()>) ` | function-lines | 84 | 40 |
| [405](../src/directory/private/archive_delivery_windows.cpp#L405) | ` dh::artifacts::namespace_definition::deliver_archive::() -> Result<PublicationLocation> ` | function-lines | 44 | 40 |
| [469](../src/directory/private/archive_delivery_windows.cpp#L469) | ` dh::artifacts::DirectoryProvider::commit_archive(PublicationRequest, VerifiedProduct, std::function<Result<void>()>) ` | complexity | 12 | 10 |
| [469](../src/directory/private/archive_delivery_windows.cpp#L469) | ` dh::artifacts::DirectoryProvider::commit_archive(PublicationRequest, VerifiedProduct, std::function<Result<void>()>) ` | function-lines | 70 | 40 |

### [src/directory/private/provider_windows.cpp](../src/directory/private/provider_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/directory/private/provider_windows.cpp#L1) | ` file ` | file-lines | 302 | 300 |
| [99](../src/directory/private/provider_windows.cpp#L99) | ` dh::artifacts::namespace_definition::replay_tree(fs::path, fs::path, fs::path, RawDropReceipt, FileInventory, DirectoryPins, std::function<Result<void>()>) ` | function-lines | 55 | 40 |
| [155](../src/directory/private/provider_windows.cpp#L155) | ` dh::artifacts::namespace_definition::commit_new_drop(fs::path, fs::path, fs::path, RawDropReceipt, FileInventory, DirectoryPins, std::function<Result<void>()>) ` | function-lines | 52 | 40 |
| [210](../src/directory/private/provider_windows.cpp#L210) | ` dh::artifacts::DirectoryProvider::commit(PublicationRequest, VerifiedProduct, std::function<Result<void>()>) ` | complexity | 15 | 10 |
| [210](../src/directory/private/provider_windows.cpp#L210) | ` dh::artifacts::DirectoryProvider::commit(PublicationRequest, VerifiedProduct, std::function<Result<void>()>) ` | function-lines | 91 | 40 |

### [src/directory/private/store_windows.cpp](../src/directory/private/store_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/directory/private/store_windows.cpp#L1) | ` file ` | file-lines | 468 | 300 |
| [100](../src/directory/private/store_windows.cpp#L100) | ` dh::artifacts::directory_detail::remove_orphan(fs::path) ` | function-lines | 44 | 40 |
| [147](../src/directory/private/store_windows.cpp#L147) | ` dh::artifacts::directory_detail::namespace_definition::recover_owned_staging(fs::path, fs::path) ` | function-lines | 55 | 40 |
| [205](../src/directory/private/store_windows.cpp#L205) | ` dh::artifacts::directory_detail::recover_staging(fs::path) ` | function-lines | 47 | 40 |
| [253](../src/directory/private/store_windows.cpp#L253) | ` dh::artifacts::directory_detail::probe_rename(fs::path) ` | complexity | 14 | 10 |
| [253](../src/directory/private/store_windows.cpp#L253) | ` dh::artifacts::directory_detail::probe_rename(fs::path) ` | function-lines | 64 | 40 |
| [341](../src/directory/private/store_windows.cpp#L341) | ` dh::artifacts::directory_detail::probe_replace(fs::path) ` | function-lines | 54 | 40 |
| [396](../src/directory/private/store_windows.cpp#L396) | ` dh::artifacts::directory_detail::read_latest(fs::path) ` | function-lines | 44 | 40 |

### [src/http/private/provider_windows.cpp](../src/http/private/provider_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/http/private/provider_windows.cpp#L1) | ` file ` | file-lines | 408 | 300 |
| [25](../src/http/private/provider_windows.cpp#L25) | ` dh::artifacts::namespace_definition::validate_http_settings(HttpPublication, bool, bool, bool) ` | complexity | 15 | 10 |
| [101](../src/http/private/provider_windows.cpp#L101) | ` dh::artifacts::namespace_definition::replay_confirmation(ReceiptPaths, std::string, ZipExport, std::function<Result<void>()>) ` | function-lines | 61 | 40 |
| [252](../src/http/private/provider_windows.cpp#L252) | ` dh::artifacts::namespace_definition::send_verified(HttpPublication, ZipExport, HttpPublicationReceipt, ReceiptPaths, PublicationBearer, std::function<Result<void>()>) ` | function-lines | 66 | 40 |
| [321](../src/http/private/provider_windows.cpp#L321) | ` dh::artifacts::HttpProvider::commit(PublicationRequest, VerifiedProduct, std::function<Result<void>()>) ` | complexity | 14 | 10 |
| [321](../src/http/private/provider_windows.cpp#L321) | ` dh::artifacts::HttpProvider::commit(PublicationRequest, VerifiedProduct, std::function<Result<void>()>) ` | function-lines | 87 | 40 |

### [src/http/private/transfer_windows.cpp](../src/http/private/transfer_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/http/private/transfer_windows.cpp#L1) | ` file ` | file-lines | 587 | 300 |
| [222](../src/http/private/transfer_windows.cpp#L222) | ` dh::artifacts::http_detail::add_transfer_headers(HttpHandle, HttpPublication, std::optional<ContentQualification>, HttpWireBody, std::string_view, std::uint64_t) ` | function-lines | 51 | 40 |
| [303](../src/http/private/transfer_windows.cpp#L303) | ` dh::artifacts::http_detail::send_archive_bytes(File, FileEvidence, bool, std::span<unsigned char>, FileHash, std::function<Result<void>()>, std::function<Result<bool>(std::string_view)>) ` | complexity | 11 | 10 |
| [303](../src/http/private/transfer_windows.cpp#L303) | ` dh::artifacts::http_detail::send_archive_bytes(File, FileEvidence, bool, std::span<unsigned char>, FileHash, std::function<Result<void>()>, std::function<Result<bool>(std::string_view)>) ` | function-lines | 52 | 40 |
| [356](../src/http/private/transfer_windows.cpp#L356) | ` dh::artifacts::http_detail::confirm_response(HttpHandle, HttpOptions, FileEvidence) ` | complexity | 14 | 10 |
| [418](../src/http/private/transfer_windows.cpp#L418) | ` dh::artifacts::http_detail::namespace_definition::transfer_request(HttpHandle, HttpOptions, File, FileEvidence, HttpWireBody, std::uint64_t, std::function<Result<void>()>, std::function<Result<void>()>) ` | complexity | 11 | 10 |
| [418](../src/http/private/transfer_windows.cpp#L418) | ` dh::artifacts::http_detail::namespace_definition::transfer_request(HttpHandle, HttpOptions, File, FileEvidence, HttpWireBody, std::uint64_t, std::function<Result<void>()>, std::function<Result<void>()>) ` | function-lines | 99 | 40 |
| [519](../src/http/private/transfer_windows.cpp#L519) | ` dh::artifacts::http_detail::send_http(HttpPublication, File, FileEvidence, std::optional<ContentQualification>, HttpWireBody, std::string, std::wstring_view, std::function<Result<void>()>, std::function<Result<void>()>) ` | complexity | 11 | 10 |
| [519](../src/http/private/transfer_windows.cpp#L519) | ` dh::artifacts::http_detail::send_http(HttpPublication, File, FileEvidence, std::optional<ContentQualification>, HttpWireBody, std::string, std::wstring_view, std::function<Result<void>()>, std::function<Result<void>()>) ` | function-lines | 68 | 40 |

### [tests/directory_test/private/artifact_archive_delivery_test.cpp](../tests/directory_test/private/artifact_archive_delivery_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [88](../tests/directory_test/private/artifact_archive_delivery_test.cpp#L88) | ` tests::ArtifactArchiveDeliveryTests::ArchiveMoveRecoversWithoutRegressingLatestAndRejectsCorruption() ` | function-lines | 75 | 40 |

### [tests/directory_test/private/network_logon_test_windows.cpp](../tests/directory_test/private/network_logon_test_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [24](../tests/directory_test/private/network_logon_test_windows.cpp#L24) | ` tests::DirectoryLogonTests::QualifiesExplicitSmbCredential() ` | function-lines | 62 | 40 |

### [tests/directory_test/private/publication_test.cpp](../tests/directory_test/private/publication_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../tests/directory_test/private/publication_test.cpp#L1) | ` file ` | file-lines | 382 | 300 |
| [39](../tests/directory_test/private/publication_test.cpp#L39) | ` tests::ArtifactDirectoryTests::PolicyEvidenceDistinguishesEqualBytesAndCannotBeReusedWithAnotherPolicy() ` | function-lines | 69 | 40 |
| [109](../tests/directory_test/private/publication_test.cpp#L109) | ` tests::ArtifactDirectoryTests::CommitsBytesAndReplaysTheSameReceipt() ` | function-lines | 41 | 40 |
| [151](../tests/directory_test/private/publication_test.cpp#L151) | ` tests::ArtifactDirectoryTests::UsesCanonicalIdentityAndFileEvidenceForNewDrops() ` | function-lines | 55 | 40 |

### [tests/directory_test/private/unreal_workflow_environment_test.cpp](../tests/directory_test/private/unreal_workflow_environment_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [56](../tests/directory_test/private/unreal_workflow_environment_test.cpp#L56) | ` tests::UnrealWorkflowEnvironmentTests::ComposesParsedCustomEnvironmentsAndReportsConflictsWithProvenance() ` | function-lines | 49 | 40 |

### [tests/directory_test/private/worker_delivery_test_windows.cpp](../tests/directory_test/private/worker_delivery_test_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [23](../tests/directory_test/private/worker_delivery_test_windows.cpp#L23) | ` tests::DirectoryWorkerTests::PublishesVerifiedFixtureToTheBoundBranchAndBuildDirectory() ` | function-lines | 43 | 40 |
| [103](../tests/directory_test/private/worker_delivery_test_windows.cpp#L103) | ` tests::DirectoryWorkerTests::QualificationPublisherWorker() ` | function-lines | 91 | 40 |
| [135](../tests/directory_test/private/worker_delivery_test_windows.cpp#L135) | ` tests::DirectoryWorkerTests::QualificationPublisherWorker::() -> dh::Result<void> ` | complexity | 12 | 10 |
| [135](../tests/directory_test/private/worker_delivery_test_windows.cpp#L135) | ` tests::DirectoryWorkerTests::QualificationPublisherWorker::() -> dh::Result<void> ` | function-lines | 57 | 40 |

### [tests/directory_test/private/workflow_publication_integration_test.cpp](../tests/directory_test/private/workflow_publication_integration_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [17](../tests/directory_test/private/workflow_publication_integration_test.cpp#L17) | ` tests::ArtifactStoreTests::ResolvesOnlyStoresReferencedByTheSelectedWorkflow() ` | function-lines | 66 | 40 |

### [tests/http_test/private/delivery_test.cpp](../tests/http_test/private/delivery_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [23](../tests/http_test/private/delivery_test.cpp#L23) | ` tests::HttpDeliveryTests::HttpPublicationFixture() ` | complexity | 14 | 10 |
| [23](../tests/http_test/private/delivery_test.cpp#L23) | ` tests::HttpDeliveryTests::HttpPublicationFixture() ` | function-lines | 96 | 40 |


## UGS distribution

### [src/ugs/private/application_payload.cpp](../src/ugs/private/application_payload.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/ugs/private/application_payload.cpp#L1) | ` file ` | file-lines | 328 | 300 |
| [145](../src/ugs/private/application_payload.cpp#L145) | ` dh::ugs::namespace_definition::validate_application_runtime(fs::path, std::string) ` | function-lines | 49 | 40 |
| [195](../src/ugs/private/application_payload.cpp#L195) | ` dh::ugs::namespace_definition::collect_application_file(fs::path, fs::path, fs::path, artifacts::FileInventory, Checkpoint) ` | function-lines | 47 | 40 |
| [243](../src/ugs/private/application_payload.cpp#L243) | ` dh::ugs::namespace_definition::application_files(fs::path, fs::path, Checkpoint) ` | function-lines | 48 | 40 |

### [src/ugs/private/application_update.cpp](../src/ugs/private/application_update.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/ugs/private/application_update.cpp#L1) | ` file ` | file-lines | 334 | 300 |
| [60](../src/ugs/private/application_update.cpp#L60) | ` dh::ugs::namespace_definition::retained_application(json::Fields, source_control::UgsApplicationSource) ` | complexity | 14 | 10 |
| [60](../src/ugs/private/application_update.cpp#L60) | ` dh::ugs::namespace_definition::retained_application(json::Fields, source_control::UgsApplicationSource) ` | function-lines | 66 | 40 |
| [127](../src/ugs/private/application_update.cpp#L127) | ` dh::ugs::namespace_definition::reuse_application(source_control::UgsApplicationSource, RetainedApplication, json::Fields, std::string_view, fs::path, fs::path, fs::path, artifacts::UgsChannel, Checkpoint, ApplicationPorts) ` | complexity | 13 | 10 |
| [127](../src/ugs/private/application_update.cpp#L127) | ` dh::ugs::namespace_definition::reuse_application(source_control::UgsApplicationSource, RetainedApplication, json::Fields, std::string_view, fs::path, fs::path, fs::path, artifacts::UgsChannel, Checkpoint, ApplicationPorts) ` | function-lines | 80 | 40 |
| [209](../src/ugs/private/application_update.cpp#L209) | ` dh::ugs::resume_application(fs::path, artifacts::UgsChannel, fs::path, fs::path, std::string_view, Checkpoint, ApplicationPorts) ` | function-lines | 47 | 40 |
| [257](../src/ugs/private/application_update.cpp#L257) | ` dh::ugs::build_application(fs::path, artifacts::UgsChannel, fs::path, Checkpoint, ApplicationPorts) ` | complexity | 11 | 10 |
| [257](../src/ugs/private/application_update.cpp#L257) | ` dh::ugs::build_application(fs::path, artifacts::UgsChannel, fs::path, Checkpoint, ApplicationPorts) ` | function-lines | 77 | 40 |

### [src/ugs/private/config.cpp](../src/ugs/private/config.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/ugs/private/config.cpp#L1) | ` file ` | file-lines | 390 | 300 |
| [28](../src/ugs/private/config.cpp#L28) | ` dh::ugs::namespace_definition::require_depot_file(std::string_view, std::string_view) ` | complexity | 14 | 10 |
| [55](../src/ugs/private/config.cpp#L55) | ` dh::ugs::namespace_definition::take_field_value(std::string_view) ` | nesting | 4 | 3 |
| [92](../src/ugs/private/config.cpp#L92) | ` dh::ugs::namespace_definition::archive_fields(std::string_view) ` | complexity | 11 | 10 |
| [92](../src/ugs/private/config.cpp#L92) | ` dh::ugs::namespace_definition::archive_fields(std::string_view) ` | function-lines | 59 | 40 |
| [188](../src/ugs/private/config.cpp#L188) | ` dh::ugs::namespace_definition::validate_editor_value(std::string_view, bool, bool, bool, bool, std::map<std::string, std::string, std::less<>>, bool) ` | complexity | 12 | 10 |
| [308](../src/ugs/private/config.cpp#L308) | ` dh::ugs::namespace_definition::scan_config(std::string_view, std::string_view, std::string_view) ` | complexity | 12 | 10 |
| [308](../src/ugs/private/config.cpp#L308) | ` dh::ugs::namespace_definition::scan_config(std::string_view, std::string_view, std::string_view) ` | function-lines | 41 | 40 |

### [src/ugs/private/editor_archive.cpp](../src/ugs/private/editor_archive.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/ugs/private/editor_archive.cpp#L1) | ` file ` | file-lines | 587 | 300 |
| [16](../src/ugs/private/editor_archive.cpp#L16) | ` dh::ugs::namespace_definition::matches_editor_project(json::Fields, source_control::EditorSource, std::string_view, std::uint64_t, std::uint64_t) ` | complexity | 14 | 10 |
| [16](../src/ugs/private/editor_archive.cpp#L16) | ` dh::ugs::namespace_definition::matches_editor_project(json::Fields, source_control::EditorSource, std::string_view, std::uint64_t, std::uint64_t) ` | function-lines | 53 | 40 |
| [110](../src/ugs/private/editor_archive.cpp#L110) | ` dh::ugs::namespace_definition::insert_retained_editor_file(json::Fields, fs::path, fs::path, EditorPayloadPath, artifacts::FileInventory) ` | complexity | 11 | 10 |
| [110](../src/ugs/private/editor_archive.cpp#L110) | ` dh::ugs::namespace_definition::insert_retained_editor_file(json::Fields, fs::path, fs::path, EditorPayloadPath, artifacts::FileInventory) ` | function-lines | 62 | 40 |
| [173](../src/ugs/private/editor_archive.cpp#L173) | ` dh::ugs::namespace_definition::retained_editor_files(json::Fields, fs::path, fs::path, Checkpoint, EditorPayloadPath) ` | function-lines | 51 | 40 |
| [225](../src/ugs/private/editor_archive.cpp#L225) | ` dh::ugs::namespace_definition::verify_editor_receipt(json::Fields, json::Fields, json::Fields, source_control::EditorSource, build::Identity, std::string_view, std::string_view, std::uint64_t, std::uint64_t) ` | function-lines | 58 | 40 |
| [284](../src/ugs/private/editor_archive.cpp#L284) | ` dh::ugs::namespace_definition::editor_resume_manifest(json::Fields, json::Fields, json::Fields, std::string_view, fs::path, fs::path, ResolvedBuild, ResolvedEditorBundle, source_control::EditorSource, Checkpoint, EditorPorts) ` | function-lines | 55 | 40 |
| [346](../src/ugs/private/editor_archive.cpp#L346) | ` dh::ugs::namespace_definition::verify_editor_resume(json::Fields, fs::path, fs::path, ResolvedBuild, ResolvedEditorBundle, fs::path, source_control::EditorSource, Checkpoint, EditorPorts) ` | function-lines | 68 | 40 |
| [415](../src/ugs/private/editor_archive.cpp#L415) | ` dh::ugs::namespace_definition::accept_editor_resume(json::Fields, VerifiedEditorResume, source_control::EditorSource, fs::path, fs::path, fs::path, std::string_view, source_control::InspectBoundEditor) ` | function-lines | 57 | 40 |
| [475](../src/ugs/private/editor_archive.cpp#L475) | ` dh::ugs::resume_editor(fs::path, fs::path, ResolvedBuild, ResolvedEditorBundle, fs::path, fs::path, std::string_view, Checkpoint, EditorPorts) ` | complexity | 14 | 10 |
| [475](../src/ugs/private/editor_archive.cpp#L475) | ` dh::ugs::resume_editor(fs::path, fs::path, ResolvedBuild, ResolvedEditorBundle, fs::path, fs::path, std::string_view, Checkpoint, EditorPorts) ` | function-lines | 56 | 40 |
| [532](../src/ugs/private/editor_archive.cpp#L532) | ` dh::ugs::export_editor(fs::path, fs::path, ResolvedEditorBundle, fs::path, artifacts::VerifiedProduct, bool, Checkpoint, source_control::InspectBoundEditor) ` | function-lines | 55 | 40 |

### [src/ugs/private/publication.cpp](../src/ugs/private/publication.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [6](../src/ugs/private/publication.cpp#L6) | ` dh::ugs::publish_archive(std::string_view, artifacts::ZipExport, artifacts::ArchiveVersion, fs::path, Checkpoint, PublishArchive) ` | function-lines | 42 | 40 |

### [src/ugs/private/receipts.cpp](../src/ugs/private/receipts.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [116](../src/ugs/private/receipts.cpp#L116) | ` dh::ugs::detail::pinned_receipt(fs::path, fs::path, fs::path, std::string_view) ` | function-lines | 47 | 40 |

### [tests/ugs_test/private/distribution_test.cpp](../tests/ugs_test/private/distribution_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../tests/ugs_test/private/distribution_test.cpp#L1) | ` file ` | file-lines | 478 | 300 |
| [292](../tests/ugs_test/private/distribution_test.cpp#L292) | ` tests::UgsDistribution::EditorReusesContentOnlyHistoryAndRejectsChangedCodeAndWorkspaceCollisions() ` | function-lines | 77 | 40 |
| [370](../tests/ugs_test/private/distribution_test.cpp#L370) | ` tests::UgsDistribution::EditorResumeAndExportRequireFullFreshSourceBeforeWriting() ` | function-lines | 44 | 40 |


## Unreal

### [src/unreal/private/build.cpp](../src/unreal/private/build.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [68](../src/unreal/private/build.cpp#L68) | ` dh::unreal_detail::compile(UnrealTools, engine::BoundOperation, HostTarget, fs::path, fs::path, UnrealProcessContext) ` | complexity | 13 | 10 |
| [68](../src/unreal/private/build.cpp#L68) | ` dh::unreal_detail::compile(UnrealTools, engine::BoundOperation, HostTarget, fs::path, fs::path, UnrealProcessContext) ` | function-lines | 69 | 40 |

### [src/unreal/private/build_binding.cpp](../src/unreal/private/build_binding.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [24](../src/unreal/private/build_binding.cpp#L24) | ` dh::unreal_build_target_resolver(fs::path, fs::path, HostTarget, bool, std::optional<UnrealEngineLifecycle>, std::optional<source_control::EngineImport>, source_control::InspectEngine) ` | function-lines | 56 | 40 |
| [30](../src/unreal/private/build_binding.cpp#L30) | ` dh::unreal_build_target_resolver::( const build::BuildSpecification &spec, const ResolvedPackageOptions &package) mutable ` | complexity | 14 | 10 |
| [30](../src/unreal/private/build_binding.cpp#L30) | ` dh::unreal_build_target_resolver::( const build::BuildSpecification &spec, const ResolvedPackageOptions &package) mutable ` | function-lines | 49 | 40 |

### [src/unreal/private/build_evidence.cpp](../src/unreal/private/build_evidence.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/build_evidence.cpp#L1) | ` file ` | file-lines | 539 | 300 |
| [18](../src/unreal/private/build_evidence.cpp#L18) | ` dh::unreal_detail::namespace_definition::manifest_text(fs::path) ` | function-lines | 42 | 40 |
| [91](../src/unreal/private/build_evidence.cpp#L91) | ` dh::unreal_detail::namespace_definition::manifest_products(fs::path) ` | function-lines | 58 | 40 |
| [155](../src/unreal/private/build_evidence.cpp#L155) | ` dh::unreal_detail::namespace_definition::manifest_receipt(std::set<fs::path>, std::string_view, fs::path, fs::path, bool) ` | function-lines | 48 | 40 |
| [204](../src/unreal/private/build_evidence.cpp#L204) | ` dh::unreal_detail::namespace_definition::validate_receipt(metadata::Fields, fs::path, fs::path, ResolvedBuild, std::string_view, std::string_view) ` | complexity | 15 | 10 |
| [204](../src/unreal/private/build_evidence.cpp#L204) | ` dh::unreal_detail::namespace_definition::validate_receipt(metadata::Fields, fs::path, fs::path, ResolvedBuild, std::string_view, std::string_view) ` | function-lines | 48 | 40 |
| [318](../src/unreal/private/build_evidence.cpp#L318) | ` dh::unreal_detail::namespace_definition::collect_binary(BuildEvidence, metadata::Fields, std::set<fs::path>, fs::path, fs::path, fs::path, std::string_view, bool) ` | complexity | 13 | 10 |
| [318](../src/unreal/private/build_evidence.cpp#L318) | ` dh::unreal_detail::namespace_definition::collect_binary(BuildEvidence, metadata::Fields, std::set<fs::path>, fs::path, fs::path, fs::path, std::string_view, bool) ` | function-lines | 41 | 40 |
| [360](../src/unreal/private/build_evidence.cpp#L360) | ` dh::unreal_detail::namespace_definition::collect_binaries(BuildEvidence, metadata::Fields, std::set<fs::path>, fs::path, fs::path, std::string_view, bool) ` | function-lines | 43 | 40 |
| [468](../src/unreal/private/build_evidence.cpp#L468) | ` dh::unreal_detail::collect_build_evidence(fs::path, ResolvedBuild, HostTarget, fs::path, fs::path) ` | function-lines | 71 | 40 |

### [src/unreal/private/build_report.cpp](../src/unreal/private/build_report.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [28](../src/unreal/private/build_report.cpp#L28) | ` dh::unreal_detail::namespace_definition::write_report_identity(std::ostream, UnrealTools, fs::path, ResolvedBuild, BuildReport) ` | function-lines | 62 | 40 |
| [91](../src/unreal/private/build_report.cpp#L91) | ` dh::unreal_detail::namespace_definition::write_report_evidence(std::ostream, BuildEvidence) ` | function-lines | 41 | 40 |
| [134](../src/unreal/private/build_report.cpp#L134) | ` dh::unreal_detail::write_build_report(fs::path, UnrealTools, fs::path, ResolvedBuild, BuildReport) ` | function-lines | 52 | 40 |

### [src/unreal/private/editor_bundle_windows.cpp](../src/unreal/private/editor_bundle_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/editor_bundle_windows.cpp#L1) | ` file ` | file-lines | 467 | 300 |
| [41](../src/unreal/private/editor_bundle_windows.cpp#L41) | ` dh::unreal_detail::namespace_definition::editor_extension(std::string_view) ` | function-lines | 54 | 40 |
| [155](../src/unreal/private/editor_bundle_windows.cpp#L155) | ` dh::unreal_detail::ugs_editor_payload_path(fs::path, fs::path) ` | complexity | 15 | 10 |
| [155](../src/unreal/private/editor_bundle_windows.cpp#L155) | ` dh::unreal_detail::ugs_editor_payload_path(fs::path, fs::path) ` | function-lines | 44 | 40 |
| [241](../src/unreal/private/editor_bundle_windows.cpp#L241) | ` dh::unreal_detail::namespace_definition::record_editor_product(fs::path, fs::path, fs::path, fs::path, bool, std::string_view, artifacts::FileInventory, std::set<std::string, std::less<>>, std::function<Result<void>()>) ` | complexity | 12 | 10 |
| [241](../src/unreal/private/editor_bundle_windows.cpp#L241) | ` dh::unreal_detail::namespace_definition::record_editor_product(fs::path, fs::path, fs::path, fs::path, bool, std::string_view, artifacts::FileInventory, std::set<std::string, std::less<>>, std::function<Result<void>()>) ` | function-lines | 62 | 40 |
| [304](../src/unreal/private/editor_bundle_windows.cpp#L304) | ` dh::unreal_detail::namespace_definition::inventory_editor_stage(fs::path, fs::path, fs::path, fs::path, std::string_view, std::function<Result<void>()>) ` | complexity | 11 | 10 |
| [304](../src/unreal/private/editor_bundle_windows.cpp#L304) | ` dh::unreal_detail::namespace_definition::inventory_editor_stage(fs::path, fs::path, fs::path, fs::path, std::string_view, std::function<Result<void>()>) ` | function-lines | 60 | 40 |
| [369](../src/unreal/private/editor_bundle_windows.cpp#L369) | ` dh::unreal_detail::EditorBundleVerification::verify(fs::path, fs::path, fs::path, fs::path, ResolvedBuild, ResolvedEditorBundle, EditorSourceEvidence, fs::path, std::function<Result<void>()>) ` | complexity | 13 | 10 |
| [369](../src/unreal/private/editor_bundle_windows.cpp#L369) | ` dh::unreal_detail::EditorBundleVerification::verify(fs::path, fs::path, fs::path, fs::path, ResolvedBuild, ResolvedEditorBundle, EditorSourceEvidence, fs::path, std::function<Result<void>()>) ` | function-lines | 88 | 40 |

### [src/unreal/private/editor_evidence.cpp](../src/unreal/private/editor_evidence.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/editor_evidence.cpp#L1) | ` file ` | file-lines | 317 | 300 |
| [141](../src/unreal/private/editor_evidence.cpp#L141) | ` dh::unreal_detail::namespace_definition::verify_tests(std::vector<json::Fields>, json::Fields) ` | complexity | 11 | 10 |
| [141](../src/unreal/private/editor_evidence.cpp#L141) | ` dh::unreal_detail::namespace_definition::verify_tests(std::vector<json::Fields>, json::Fields) ` | function-lines | 73 | 40 |
| [215](../src/unreal/private/editor_evidence.cpp#L215) | ` dh::unreal_detail::namespace_definition::report_count(std::string_view, std::istream) ` | function-lines | 61 | 40 |

### [src/unreal/private/editor_receipts_windows.cpp](../src/unreal/private/editor_receipts_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/editor_receipts_windows.cpp#L1) | ` file ` | file-lines | 445 | 300 |
| [139](../src/unreal/private/editor_receipts_windows.cpp#L139) | ` dh::unreal_detail::inspect_modules(fs::path, std::string_view, std::set<std::string, std::less<>>) ` | complexity | 15 | 10 |
| [139](../src/unreal/private/editor_receipts_windows.cpp#L139) | ` dh::unreal_detail::inspect_modules(fs::path, std::string_view, std::set<std::string, std::less<>>) ` | function-lines | 80 | 40 |
| [273](../src/unreal/private/editor_receipts_windows.cpp#L273) | ` dh::unreal_detail::receipt_relative(std::string_view, fs::path) ` | function-lines | 41 | 40 |
| [315](../src/unreal/private/editor_receipts_windows.cpp#L315) | ` dh::unreal_detail::require_declared_modules(fs::path, std::set<std::string, std::less<>>) ` | function-lines | 47 | 40 |
| [383](../src/unreal/private/editor_receipts_windows.cpp#L383) | ` dh::unreal_detail::verify_ugs_version(fs::path, fs::path, std::string_view, EditorSourceEvidence) ` | function-lines | 61 | 40 |

### [src/unreal/private/editor_runtime_windows.cpp](../src/unreal/private/editor_runtime_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/editor_runtime_windows.cpp#L1) | ` file ` | file-lines | 468 | 300 |
| [50](../src/unreal/private/editor_runtime_windows.cpp#L50) | ` dh::unreal_detail::copy_runtime_file(fs::path, fs::path, fs::path, fs::path, std::function<Result<void>()>) ` | complexity | 14 | 10 |
| [50](../src/unreal/private/editor_runtime_windows.cpp#L50) | ` dh::unreal_detail::copy_runtime_file(fs::path, fs::path, fs::path, fs::path, std::function<Result<void>()>) ` | function-lines | 76 | 40 |
| [162](../src/unreal/private/editor_runtime_windows.cpp#L162) | ` dh::unreal_detail::collect_content(fs::path, fs::path, fs::path, fs::path, fs::path, std::function<Result<void>()>) ` | complexity | 12 | 10 |
| [162](../src/unreal/private/editor_runtime_windows.cpp#L162) | ` dh::unreal_detail::collect_content(fs::path, fs::path, fs::path, fs::path, fs::path, std::function<Result<void>()>) ` | function-lines | 55 | 40 |
| [237](../src/unreal/private/editor_runtime_windows.cpp#L237) | ` dh::unreal_detail::stage_dependency(fs::path, fs::path, fs::path, fs::path, metadata::Fields, std::function<Result<void>()>) ` | complexity | 14 | 10 |
| [237](../src/unreal/private/editor_runtime_windows.cpp#L237) | ` dh::unreal_detail::stage_dependency(fs::path, fs::path, fs::path, fs::path, metadata::Fields, std::function<Result<void>()>) ` | function-lines | 82 | 40 |
| [341](../src/unreal/private/editor_runtime_windows.cpp#L341) | ` dh::unreal_detail::namespace_definition::verify_ugs_launch(metadata::Fields, fs::path, fs::path, std::string_view, std::int64_t) ` | function-lines | 41 | 40 |
| [384](../src/unreal/private/editor_runtime_windows.cpp#L384) | ` dh::unreal_detail::collect_runtime(fs::path, fs::path, fs::path, fs::path, std::string_view, std::int64_t, std::function<Result<void>()>) ` | complexity | 15 | 10 |
| [384](../src/unreal/private/editor_runtime_windows.cpp#L384) | ` dh::unreal_detail::collect_runtime(fs::path, fs::path, fs::path, fs::path, std::string_view, std::int64_t, std::function<Result<void>()>) ` | function-lines | 83 | 40 |

### [src/unreal/private/engine_discovery.cpp](../src/unreal/private/engine_discovery.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/engine_discovery.cpp#L1) | ` file ` | file-lines | 594 | 300 |
| [209](../src/unreal/private/engine_discovery.cpp#L209) | ` dh::unreal_discovery::namespace_definition::inspect_tool_paths(UnrealEngineLifecycle, NativePlatform, HostTarget, bool) ` | function-lines | 52 | 40 |
| [279](../src/unreal/private/engine_discovery.cpp#L279) | ` dh::unreal_discovery::namespace_definition::diagnose_tools(UnrealEngineLifecycle, NativePlatform, HostTarget, bool) ` | complexity | 13 | 10 |
| [279](../src/unreal/private/engine_discovery.cpp#L279) | ` dh::unreal_discovery::namespace_definition::diagnose_tools(UnrealEngineLifecycle, NativePlatform, HostTarget, bool) ` | function-lines | 54 | 40 |
| [428](../src/unreal/private/engine_discovery.cpp#L428) | ` dh::unreal_detail::bundled_dotnet_hosts(fs::path, HostTarget) ` | complexity | 13 | 10 |
| [428](../src/unreal/private/engine_discovery.cpp#L428) | ` dh::unreal_detail::bundled_dotnet_hosts(fs::path, HostTarget) ` | function-lines | 41 | 40 |

### [src/unreal/private/environment.cpp](../src/unreal/private/environment.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/environment.cpp#L1) | ` file ` | file-lines | 460 | 300 |
| [138](../src/unreal/private/environment.cpp#L138) | ` dh::namespace_definition::tool_scope(std::span<const Capability>) ` | complexity | 11 | 10 |
| [221](../src/unreal/private/environment.cpp#L221) | ` dh::namespace_definition::source_recipe(std::span<const Capability>, bool, SourceVersions) ` | complexity | 13 | 10 |
| [221](../src/unreal/private/environment.cpp#L221) | ` dh::namespace_definition::source_recipe(std::span<const Capability>, bool, SourceVersions) ` | function-lines | 53 | 40 |
| [315](../src/unreal/private/environment.cpp#L315) | ` dh::resolve_unreal_environment(UnrealBuildIdentity, UnrealEnvironmentPlatform, UnrealEnvironmentPlatform, std::span<const Capability>, std::span<const environment::Recipe>, std::string_view, bool) ` | function-lines | 53 | 40 |
| [404](../src/unreal/private/environment.cpp#L404) | ` dh::resolve_unreal_environment(std::filesystem::path, UnrealEnvironmentRequest, std::span<const environment::Recipe>, UnrealEngineLifecycle) ` | complexity | 11 | 10 |
| [404](../src/unreal/private/environment.cpp#L404) | ` dh::resolve_unreal_environment(std::filesystem::path, UnrealEnvironmentRequest, std::span<const environment::Recipe>, UnrealEngineLifecycle) ` | function-lines | 56 | 40 |

### [src/unreal/private/environment_windows.cpp](../src/unreal/private/environment_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/environment_windows.cpp#L1) | ` file ` | file-lines | 537 | 300 |
| [198](../src/unreal/private/environment_windows.cpp#L198) | ` dh::unreal_discovery::namespace_definition::netfx_registry_version(std::string_view) ` | function-lines | 41 | 40 |
| [452](../src/unreal/private/environment_windows.cpp#L452) | ` dh::unreal_detail::inspect_netfx_sdk(fs::path, NetFxRegistry) ` | complexity | 15 | 10 |
| [452](../src/unreal/private/environment_windows.cpp#L452) | ` dh::unreal_detail::inspect_netfx_sdk(fs::path, NetFxRegistry) ` | function-lines | 69 | 40 |

### [src/unreal/private/installed_platform_metadata.cpp](../src/unreal/private/installed_platform_metadata.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [27](../src/unreal/private/installed_platform_metadata.cpp#L27) | ` dh::unreal_target_metadata::namespace_definition::row_fields(std::string_view) ` | complexity | 12 | 10 |
| [27](../src/unreal/private/installed_platform_metadata.cpp#L27) | ` dh::unreal_target_metadata::namespace_definition::row_fields(std::string_view) ` | function-lines | 41 | 40 |
| [83](../src/unreal/private/installed_platform_metadata.cpp#L83) | ` dh::unreal_target_metadata::namespace_definition::parse_installed_variant(std::string_view, std::string_view) ` | complexity | 11 | 10 |
| [83](../src/unreal/private/installed_platform_metadata.cpp#L83) | ` dh::unreal_target_metadata::namespace_definition::parse_installed_variant(std::string_view, std::string_view) ` | function-lines | 41 | 40 |
| [126](../src/unreal/private/installed_platform_metadata.cpp#L126) | ` dh::unreal_target_metadata::installed_variants(std::string_view, std::string_view) ` | complexity | 14 | 10 |
| [126](../src/unreal/private/installed_platform_metadata.cpp#L126) | ` dh::unreal_target_metadata::installed_variants(std::string_view, std::string_view) ` | function-lines | 62 | 40 |

### [src/unreal/private/io_store_listing.cpp](../src/unreal/private/io_store_listing.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/io_store_listing.cpp#L1) | ` file ` | file-lines | 322 | 300 |
| [98](../src/unreal/private/io_store_listing.cpp#L98) | ` namespace_definition::verify_io_store_chunk(IoStoreRow, std::string_view, std::span<const std::uint64_t>, std::set<std::string>) ` | complexity | 13 | 10 |
| [98](../src/unreal/private/io_store_listing.cpp#L98) | ` namespace_definition::verify_io_store_chunk(IoStoreRow, std::string_view, std::span<const std::uint64_t>, std::set<std::string>) ` | function-lines | 52 | 40 |
| [157](../src/unreal/private/io_store_listing.cpp#L157) | ` namespace_definition::record_io_store_export(IoStoreRow, std::string_view, std::string_view, std::map<std::string, dh::PakPackage>) ` | function-lines | 48 | 40 |
| [206](../src/unreal/private/io_store_listing.cpp#L206) | ` namespace_definition::verify_io_store_path(IoStoreRow, std::string_view, bool, bool) ` | complexity | 12 | 10 |
| [280](../src/unreal/private/io_store_listing.cpp#L280) | ` dh::parse_io_store_listing(std::string_view, std::string_view, std::string_view, std::uint32_t, std::span<const std::uint64_t>) ` | function-lines | 41 | 40 |

### [src/unreal/private/operations.cpp](../src/unreal/private/operations.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/operations.cpp#L1) | ` file ` | file-lines | 311 | 300 |
| [50](../src/unreal/private/operations.cpp#L50) | ` dh::namespace_definition::package_availability(engine::LowerRequest, bool, bool) ` | complexity | 12 | 10 |
| [50](../src/unreal/private/operations.cpp#L50) | ` dh::namespace_definition::package_availability(engine::LowerRequest, bool, bool) ` | function-lines | 50 | 40 |
| [101](../src/unreal/private/operations.cpp#L101) | ` dh::namespace_definition::lower_package(UnrealTools, engine::LowerRequest) ` | complexity | 14 | 10 |
| [101](../src/unreal/private/operations.cpp#L101) | ` dh::namespace_definition::lower_package(UnrealTools, engine::LowerRequest) ` | function-lines | 70 | 40 |
| [241](../src/unreal/private/operations.cpp#L241) | ` dh::UnrealOperationPorts::run(engine::LowerRequest, engine::Work, std::optional<artifacts::VerifiedProduct>, UnrealProcessContext) ` | complexity | 15 | 10 |
| [241](../src/unreal/private/operations.cpp#L241) | ` dh::UnrealOperationPorts::run(engine::LowerRequest, engine::Work, std::optional<artifacts::VerifiedProduct>, UnrealProcessContext) ` | function-lines | 70 | 40 |

### [src/unreal/private/ordinary_package.cpp](../src/unreal/private/ordinary_package.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/ordinary_package.cpp#L1) | ` file ` | file-lines | 415 | 300 |
| [92](../src/unreal/private/ordinary_package.cpp#L92) | ` dh::namespace_definition::write_package_report(fs::path, UnrealTools, ResolvedBuild, ResolvedPackageOptions, HostTarget, std::vector<std::string>, PackageRun) ` | function-lines | 57 | 40 |
| [181](../src/unreal/private/ordinary_package.cpp#L181) | ` dh::namespace_definition::inspect_package_run(PackageRun, UnrealTools, ResolvedBuild, HostTarget, fs::path, fs::path) ` | function-lines | 49 | 40 |
| [255](../src/unreal/private/ordinary_package.cpp#L255) | ` dh::namespace_definition::write_default_package_report(engine::LowerRequest, int, bool) ` | complexity | 12 | 10 |
| [255](../src/unreal/private/ordinary_package.cpp#L255) | ` dh::namespace_definition::write_default_package_report(engine::LowerRequest, int, bool) ` | function-lines | 56 | 40 |
| [313](../src/unreal/private/ordinary_package.cpp#L313) | ` dh::unreal_detail::check_package_variant(build::BuildSpecification, ResolvedPackageOptions) ` | complexity | 14 | 10 |
| [313](../src/unreal/private/ordinary_package.cpp#L313) | ` dh::unreal_detail::check_package_variant(build::BuildSpecification, ResolvedPackageOptions) ` | function-lines | 42 | 40 |

### [src/unreal/private/ordinary_package_evidence.cpp](../src/unreal/private/ordinary_package_evidence.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/ordinary_package_evidence.cpp#L1) | ` file ` | file-lines | 325 | 300 |
| [78](../src/unreal/private/ordinary_package_evidence.cpp#L78) | ` dh::unreal_detail::has_package_files(fs::path, fs::path) ` | complexity | 11 | 10 |
| [120](../src/unreal/private/ordinary_package_evidence.cpp#L120) | ` dh::unreal_detail::namespace_definition::validate_named_receipt(unreal_target_metadata::Fields, ResolvedBuild, fs::path, fs::path, std::string_view, bool) ` | complexity | 15 | 10 |
| [120](../src/unreal/private/ordinary_package_evidence.cpp#L120) | ` dh::unreal_detail::namespace_definition::validate_named_receipt(unreal_target_metadata::Fields, ResolvedBuild, fs::path, fs::path, std::string_view, bool) ` | function-lines | 57 | 40 |
| [178](../src/unreal/private/ordinary_package_evidence.cpp#L178) | ` dh::unreal_detail::namespace_definition::verify_package_launch(unreal_target_metadata::Fields, fs::path, fs::path, fs::path, fs::path) ` | complexity | 11 | 10 |
| [219](../src/unreal/private/ordinary_package_evidence.cpp#L219) | ` dh::unreal_detail::namespace_definition::package_receipt_path(UnrealTools, ResolvedBuild, std::string_view, fs::path, bool) ` | complexity | 11 | 10 |
| [219](../src/unreal/private/ordinary_package_evidence.cpp#L219) | ` dh::unreal_detail::namespace_definition::package_receipt_path(UnrealTools, ResolvedBuild, std::string_view, fs::path, bool) ` | function-lines | 62 | 40 |

### [src/unreal/private/package_inventory_windows.cpp](../src/unreal/private/package_inventory_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/package_inventory_windows.cpp#L1) | ` file ` | file-lines | 523 | 300 |
| [98](../src/unreal/private/package_inventory_windows.cpp#L98) | ` dh::unreal_detail::namespace_definition::collect_stage_entry(fs::path, fs::path, Containers, StageInventory) ` | function-lines | 46 | 40 |
| [265](../src/unreal/private/package_inventory_windows.cpp#L265) | ` dh::unreal_detail::namespace_definition::StageInspector::inspect_pak(fs::path, std::string) ` | complexity | 12 | 10 |
| [265](../src/unreal/private/package_inventory_windows.cpp#L265) | ` dh::unreal_detail::namespace_definition::StageInspector::inspect_pak(fs::path, std::string) ` | function-lines | 67 | 40 |
| [333](../src/unreal/private/package_inventory_windows.cpp#L333) | ` dh::unreal_detail::namespace_definition::StageInspector::inspect_io_container(fs::path, std::string, Payloads) ` | complexity | 15 | 10 |
| [333](../src/unreal/private/package_inventory_windows.cpp#L333) | ` dh::unreal_detail::namespace_definition::StageInspector::inspect_io_container(fs::path, std::string, Payloads) ` | function-lines | 94 | 40 |
| [429](../src/unreal/private/package_inventory_windows.cpp#L429) | ` dh::unreal_detail::namespace_definition::inspect_containers(Containers, StageInspector, PackageContainer, std::string_view) ` | complexity | 13 | 10 |
| [429](../src/unreal/private/package_inventory_windows.cpp#L429) | ` dh::unreal_detail::namespace_definition::inspect_containers(Containers, StageInspector, PackageContainer, std::string_view) ` | function-lines | 57 | 40 |

### [src/unreal/private/package_product.hpp](../src/unreal/private/package_product.hpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [52](../src/unreal/private/package_product.hpp#L52) | ` dh::unreal_detail::StrictPackageVerification::product(fs::path, fs::path, build::Identity, artifacts::FileInventory, ResolvedPackageOptions, std::string, PackageContainer, bool, std::optional<artifacts::ContentQualification>, std::optional<source_control::EngineImport>, std::int64_t) ` | complexity | 14 | 10 |
| [52](../src/unreal/private/package_product.hpp#L52) | ` dh::unreal_detail::StrictPackageVerification::product(fs::path, fs::path, build::Identity, artifacts::FileInventory, ResolvedPackageOptions, std::string, PackageContainer, bool, std::optional<artifacts::ContentQualification>, std::optional<source_control::EngineImport>, std::int64_t) ` | function-lines | 61 | 40 |

### [src/unreal/private/package_project_windows.cpp](../src/unreal/private/package_project_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/package_project_windows.cpp#L1) | ` file ` | file-lines | 325 | 300 |
| [13](../src/unreal/private/package_project_windows.cpp#L13) | ` dh::validate_unreal_package_output(fs::path, fs::path) ` | function-lines | 45 | 40 |
| [13](../src/unreal/private/package_project_windows.cpp#L13) | ` dh::validate_unreal_package_output(fs::path, fs::path) ` | nesting | 4 | 3 |
| [114](../src/unreal/private/package_project_windows.cpp#L114) | ` dh::unreal_detail::copy_package_tree(fs::path, fs::path) ` | complexity | 14 | 10 |
| [114](../src/unreal/private/package_project_windows.cpp#L114) | ` dh::unreal_detail::copy_package_tree(fs::path, fs::path) ` | function-lines | 51 | 40 |
| [168](../src/unreal/private/package_project_windows.cpp#L168) | ` dh::unreal_detail::namespace_definition::configure_boot(fs::path, std::string) ` | function-lines | 48 | 40 |
| [218](../src/unreal/private/package_project_windows.cpp#L218) | ` dh::unreal_detail::prepare_package_project(fs::path, fs::path, dh::ResolvedPackageOptions) ` | function-lines | 42 | 40 |

### [src/unreal/private/package_report_windows.cpp](../src/unreal/private/package_report_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/package_report_windows.cpp#L1) | ` file ` | file-lines | 390 | 300 |
| [75](../src/unreal/private/package_report_windows.cpp#L75) | ` dh::unreal_detail::namespace_definition::write_content_header(std::ostream, ResolvedContentPolicy, dh::build::Identity, StageInventory, std::string_view) ` | function-lines | 54 | 40 |
| [130](../src/unreal/private/package_report_windows.cpp#L130) | ` dh::unreal_detail::namespace_definition::write_inventory_header(std::ostream, SelectedPackageBuild, dh::build::Identity, StageInventory, std::string_view, PackageContainer, std::optional<source_control::GitWorkspace>) ` | function-lines | 62 | 40 |
| [219](../src/unreal/private/package_report_windows.cpp#L219) | ` dh::unreal_detail::write_content_report(fs::path, dh::ResolvedContentPolicy, dh::build::Identity, dh::ExpectedPackages, StageInventory, dh::PackageReasons, dh::PackageComparison, bool) ` | complexity | 14 | 10 |
| [219](../src/unreal/private/package_report_windows.cpp#L219) | ` dh::unreal_detail::write_content_report(fs::path, dh::ResolvedContentPolicy, dh::build::Identity, dh::ExpectedPackages, StageInventory, dh::PackageReasons, dh::PackageComparison, bool) ` | function-lines | 88 | 40 |
| [308](../src/unreal/private/package_report_windows.cpp#L308) | ` dh::unreal_detail::write_inventory(fs::path, SelectedPackageBuild, dh::build::Identity, fs::path, dh::ExpectedPackages, StageInventory, dh::PackageComparison, std::string_view, std::optional<bool>, std::vector<std::string>, std::optional<std::string>, dh::PackageContainer, std::optional<ContentReport>, std::optional<dh::source_control::GitWorkspace>) ` | complexity | 12 | 10 |
| [308](../src/unreal/private/package_report_windows.cpp#L308) | ` dh::unreal_detail::write_inventory(fs::path, SelectedPackageBuild, dh::build::Identity, fs::path, dh::ExpectedPackages, StageInventory, dh::PackageComparison, std::string_view, std::optional<bool>, std::vector<std::string>, std::optional<std::string>, dh::PackageContainer, std::optional<ContentReport>, std::optional<dh::source_control::GitWorkspace>) ` | function-lines | 82 | 40 |

### [src/unreal/private/package_target_windows.cpp](../src/unreal/private/package_target_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/package_target_windows.cpp#L1) | ` file ` | file-lines | 416 | 300 |
| [13](../src/unreal/private/package_target_windows.cpp#L13) | ` dh::unreal_detail::namespace_definition::matches_staged_binary(metadata::Fields, std::string_view, build::Identity, SelectedPackageBuild, fs::path, fs::path, artifacts::FileInventory::mapped_type) ` | complexity | 15 | 10 |
| [13](../src/unreal/private/package_target_windows.cpp#L13) | ` dh::unreal_detail::namespace_definition::matches_staged_binary(metadata::Fields, std::string_view, build::Identity, SelectedPackageBuild, fs::path, fs::path, artifacts::FileInventory::mapped_type) ` | function-lines | 63 | 40 |
| [124](../src/unreal/private/package_target_windows.cpp#L124) | ` dh::unreal_detail::namespace_definition::staged_candidate(std::string_view, std::uintmax_t, fs::path, fs::path, std::string_view) ` | complexity | 11 | 10 |
| [218](../src/unreal/private/package_target_windows.cpp#L218) | ` dh::unreal_detail::namespace_definition::matches_staged_receipt(fs::path, fs::path, fs::path, std::string_view, bool, build::Identity, bool, SelectedPackageBuild, artifacts::FileInventory::mapped_type) ` | complexity | 11 | 10 |
| [218](../src/unreal/private/package_target_windows.cpp#L218) | ` dh::unreal_detail::namespace_definition::matches_staged_receipt(fs::path, fs::path, fs::path, std::string_view, bool, build::Identity, bool, SelectedPackageBuild, artifacts::FileInventory::mapped_type) ` | function-lines | 48 | 40 |
| [269](../src/unreal/private/package_target_windows.cpp#L269) | ` dh::unreal_detail::staged_game(fs::path, fs::path, dh::ResolvedBuild) ` | complexity | 13 | 10 |
| [269](../src/unreal/private/package_target_windows.cpp#L269) | ` dh::unreal_detail::staged_game(fs::path, fs::path, dh::ResolvedBuild) ` | function-lines | 79 | 40 |
| [351](../src/unreal/private/package_target_windows.cpp#L351) | ` dh::unreal_detail::staged_target(fs::path, fs::path, dh::build::Identity, StageInventory, bool, SelectedPackageBuild) ` | function-lines | 65 | 40 |

### [src/unreal/private/package_tools_windows.cpp](../src/unreal/private/package_tools_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [9](../src/unreal/private/package_tools_windows.cpp#L9) | ` dh::unreal_detail::invoke(fs::path, std::string, fs::path, std::vector<std::string>, dh::UnrealProcessContext, unsigned) ` | complexity | 11 | 10 |
| [9](../src/unreal/private/package_tools_windows.cpp#L9) | ` dh::unreal_detail::invoke(fs::path, std::string, fs::path, std::vector<std::string>, dh::UnrealProcessContext, unsigned) ` | function-lines | 56 | 40 |
| [133](../src/unreal/private/package_tools_windows.cpp#L133) | ` dh::unreal_detail::verify_package_boot(StagedGame, fs::path, UnrealProcessContext, NullRhiShaderModel) ` | function-lines | 43 | 40 |

### [src/unreal/private/package_windows.cpp](../src/unreal/private/package_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/package_windows.cpp#L1) | ` file ` | file-lines | 600 | 300 |
| [49](../src/unreal/private/package_windows.cpp#L49) | ` dh::unreal_detail::PackageProducts::cook() ` | complexity | 12 | 10 |
| [49](../src/unreal/private/package_windows.cpp#L49) | ` dh::unreal_detail::PackageProducts::cook() ` | function-lines | 68 | 40 |
| [224](../src/unreal/private/package_windows.cpp#L224) | ` dh::unreal_detail::PackageProducts::qualify_target(fs::path, build::Identity, bool) ` | complexity | 13 | 10 |
| [386](../src/unreal/private/package_windows.cpp#L386) | ` dh::unreal_detail::PackageProducts::verify(build::Identity, std::optional<ContentReport>, std::optional<source_control::EngineImport>, source_control::InspectProject) ` | complexity | 15 | 10 |
| [386](../src/unreal/private/package_windows.cpp#L386) | ` dh::unreal_detail::PackageProducts::verify(build::Identity, std::optional<ContentReport>, std::optional<source_control::EngineImport>, source_control::InspectProject) ` | function-lines | 49 | 40 |
| [509](../src/unreal/private/package_windows.cpp#L509) | ` dh::unreal_detail::package_selected(UnrealTools, HostTarget, ResolvedBuild, ResolvedPackageOptions, fs::path, fs::path, std::optional<dh::artifacts::VerifiedProduct>, UnrealProcessContext) ` | complexity | 15 | 10 |
| [509](../src/unreal/private/package_windows.cpp#L509) | ` dh::unreal_detail::package_selected(UnrealTools, HostTarget, ResolvedBuild, ResolvedPackageOptions, fs::path, fs::path, std::optional<dh::artifacts::VerifiedProduct>, UnrealProcessContext) ` | function-lines | 91 | 40 |

### [src/unreal/private/packaging_discovery_windows.cpp](../src/unreal/private/packaging_discovery_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/packaging_discovery_windows.cpp#L1) | ` file ` | file-lines | 330 | 300 |
| [234](../src/unreal/private/packaging_discovery_windows.cpp#L234) | ` dh::identify_unreal_environment(fs::path) ` | function-lines | 62 | 40 |

### [src/unreal/private/prerequisite_inspection_windows.cpp](../src/unreal/private/prerequisite_inspection_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/prerequisite_inspection_windows.cpp#L1) | ` file ` | file-lines | 511 | 300 |
| [44](../src/unreal/private/prerequisite_inspection_windows.cpp#L44) | ` dh::namespace_definition::bundled_dotnet(fs::path, UnrealDotnetScope) ` | complexity | 13 | 10 |
| [44](../src/unreal/private/prerequisite_inspection_windows.cpp#L44) | ` dh::namespace_definition::bundled_dotnet(fs::path, UnrealDotnetScope) ` | function-lines | 85 | 40 |
| [176](../src/unreal/private/prerequisite_inspection_windows.cpp#L176) | ` dh::namespace_definition::observe_versioned_directories(std::span<const fs::path>, VersionConstraint, Result<bool>, std::string_view, std::optional<Version>) ` | complexity | 13 | 10 |
| [176](../src/unreal/private/prerequisite_inspection_windows.cpp#L176) | ` dh::namespace_definition::observe_versioned_directories(std::span<const fs::path>, VersionConstraint, Result<bool>, std::string_view, std::optional<Version>) ` | function-lines | 60 | 40 |
| [356](../src/unreal/private/prerequisite_inspection_windows.cpp#L356) | ` dh::namespace_definition::source_observation(UnrealEngineLifecycle, environment::RequirementId, VersionConstraint, UnrealSourceProbeScope) ` | complexity | 15 | 10 |
| [356](../src/unreal/private/prerequisite_inspection_windows.cpp#L356) | ` dh::namespace_definition::source_observation(UnrealEngineLifecycle, environment::RequirementId, VersionConstraint, UnrealSourceProbeScope) ` | function-lines | 78 | 40 |
| [436](../src/unreal/private/prerequisite_inspection_windows.cpp#L436) | ` dh::observe_unreal_requirement(fs::path, environment::RequirementId, environment::VersionConstraint, UnrealDotnetScope) ` | complexity | 12 | 10 |
| [436](../src/unreal/private/prerequisite_inspection_windows.cpp#L436) | ` dh::observe_unreal_requirement(fs::path, environment::RequirementId, environment::VersionConstraint, UnrealDotnetScope) ` | function-lines | 64 | 40 |

### [src/unreal/private/probe.cpp](../src/unreal/private/probe.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [15](../src/unreal/private/probe.cpp#L15) | ` dh::UnrealOperationPorts::probe(engine::ProbeRequest) ` | function-lines | 49 | 40 |

### [src/unreal/private/project_discovery.cpp](../src/unreal/private/project_discovery.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/project_discovery.cpp#L1) | ` file ` | file-lines | 499 | 300 |
| [87](../src/unreal/private/project_discovery.cpp#L87) | ` dh::unreal_discovery::namespace_definition::inspect_source_entry(fs::directory_entry, ProjectEvidence, std::vector<fs::path>, bool) ` | complexity | 12 | 10 |
| [87](../src/unreal/private/project_discovery.cpp#L87) | ` dh::unreal_discovery::namespace_definition::inspect_source_entry(fs::directory_entry, ProjectEvidence, std::vector<fs::path>, bool) ` | function-lines | 60 | 40 |
| [148](../src/unreal/private/project_discovery.cpp#L148) | ` dh::unreal_discovery::namespace_definition::scan_source(fs::path, ProjectEvidence) ` | complexity | 12 | 10 |
| [148](../src/unreal/private/project_discovery.cpp#L148) | ` dh::unreal_discovery::namespace_definition::scan_source(fs::path, ProjectEvidence) ` | function-lines | 52 | 40 |
| [301](../src/unreal/private/project_discovery.cpp#L301) | ` dh::unreal_discovery::namespace_definition::observe_project_settings(ProjectEvidence, metadata::Fields, fs::path) ` | complexity | 11 | 10 |
| [301](../src/unreal/private/project_discovery.cpp#L301) | ` dh::unreal_discovery::namespace_definition::observe_project_settings(ProjectEvidence, metadata::Fields, fs::path) ` | function-lines | 49 | 40 |

### [src/unreal/private/source_package_expectations.cpp](../src/unreal/private/source_package_expectations.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/source_package_expectations.cpp#L1) | ` file ` | file-lines | 483 | 300 |
| [25](../src/unreal/private/source_package_expectations.cpp#L25) | ` dh::expected_packages(PackageGraph, PackageReasons, PackageReasons) ` | function-lines | 62 | 40 |
| [274](../src/unreal/private/source_package_expectations.cpp#L274) | ` dh::namespace_definition::record_cook_instigator(std::string_view, PackageGraph, PackageReasons, std::map<std::string, std::string>) ` | function-lines | 43 | 40 |
| [319](../src/unreal/private/source_package_expectations.cpp#L319) | ` dh::cook_list_packages(std::string_view, PackageReasons) ` | complexity | 12 | 10 |
| [319](../src/unreal/private/source_package_expectations.cpp#L319) | ` dh::cook_list_packages(std::string_view, PackageReasons) ` | function-lines | 66 | 40 |

### [src/unreal/private/source_setup.cpp](../src/unreal/private/source_setup.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/source_setup.cpp#L1) | ` file ` | file-lines | 426 | 300 |
| [19](../src/unreal/private/source_setup.cpp#L19) | ` dh::namespace_definition::dotnet_sdk_available(fs::path) ` | complexity | 11 | 10 |
| [93](../src/unreal/private/source_setup.cpp#L93) | ` dh::unreal_detail::automation_scripts_available(fs::path) ` | complexity | 12 | 10 |
| [93](../src/unreal/private/source_setup.cpp#L93) | ` dh::unreal_detail::automation_scripts_available(fs::path) ` | function-lines | 45 | 40 |
| [146](../src/unreal/private/source_setup.cpp#L146) | ` dh::namespace_definition::inspect_build_prerequisites(UnrealEngineLifecycle, bool, bool, UnrealSourcePreparation, auto) ` | complexity | 14 | 10 |
| [146](../src/unreal/private/source_setup.cpp#L146) | ` dh::namespace_definition::inspect_build_prerequisites(UnrealEngineLifecycle, bool, bool, UnrealSourcePreparation, auto) ` | function-lines | 61 | 40 |
| [237](../src/unreal/private/source_setup.cpp#L237) | ` dh::namespace_definition::inspect_target_prerequisites(UnrealEngineLifecycle, bool, bool, bool, bool, auto) ` | function-lines | 43 | 40 |
| [292](../src/unreal/private/source_setup.cpp#L292) | ` dh::namespace_definition::source_setup_needs(UnrealEngineLifecycle, std::span<const Operation>) ` | complexity | 13 | 10 |
| [355](../src/unreal/private/source_setup.cpp#L355) | ` dh::inspect_unreal_source_setup(UnrealEngineLifecycle, HostTarget, std::span<const Operation>) ` | complexity | 12 | 10 |
| [355](../src/unreal/private/source_setup.cpp#L355) | ` dh::inspect_unreal_source_setup(UnrealEngineLifecycle, HostTarget, std::span<const Operation>) ` | function-lines | 70 | 40 |
| [378](../src/unreal/private/source_setup.cpp#L378) | ` dh::inspect_unreal_source_setup::(std::string name, const fs::path &source, std::vector<std::string> arguments, std::vector<std::string_view> provides = 0 ) ` | nesting | 4 | 3 |

### [src/unreal/private/staged_package_listings.cpp](../src/unreal/private/staged_package_listings.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [111](../src/unreal/private/staged_package_listings.cpp#L111) | ` namespace_definition::record_pak_package(std::string_view, std::string, std::string_view, std::map<std::string, dh::PakPackage>, std::set<std::string>) ` | complexity | 12 | 10 |
| [111](../src/unreal/private/staged_package_listings.cpp#L111) | ` namespace_definition::record_pak_package(std::string_view, std::string, std::string_view, std::map<std::string, dh::PakPackage>, std::set<std::string>) ` | function-lines | 46 | 40 |
| [201](../src/unreal/private/staged_package_listings.cpp#L201) | ` dh::parse_pak_listing(std::string_view, std::string_view, PakListingFormat) ` | complexity | 14 | 10 |
| [201](../src/unreal/private/staged_package_listings.cpp#L201) | ` dh::parse_pak_listing(std::string_view, std::string_view, PakListingFormat) ` | function-lines | 75 | 40 |

### [src/unreal/private/staged_package_paths.hpp](../src/unreal/private/staged_package_paths.hpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [43](../src/unreal/private/staged_package_paths.hpp#L43) | ` dh::unreal_detail::staged_package_id(std::string_view, std::string_view) ` | complexity | 12 | 10 |
| [43](../src/unreal/private/staged_package_paths.hpp#L43) | ` dh::unreal_detail::staged_package_id(std::string_view, std::string_view) ` | nesting | 4 | 3 |

### [src/unreal/private/stock_targets.cpp](../src/unreal/private/stock_targets.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [36](../src/unreal/private/stock_targets.cpp#L36) | ` dh::unreal_discovery::namespace_definition::stock_receipt_matches(metadata::Fields, fs::path, NativePlatform, std::string_view, BuildRole, BuildConfiguration, std::string_view) ` | complexity | 12 | 10 |
| [36](../src/unreal/private/stock_targets.cpp#L36) | ` dh::unreal_discovery::namespace_definition::stock_receipt_matches(metadata::Fields, fs::path, NativePlatform, std::string_view, BuildRole, BuildConfiguration, std::string_view) ` | function-lines | 43 | 40 |
| [80](../src/unreal/private/stock_targets.cpp#L80) | ` dh::unreal_discovery::namespace_definition::stock_receipt(fs::path, NativePlatform, std::string_view, BuildRole, BuildConfiguration, std::string_view) ` | function-lines | 56 | 40 |

### [src/unreal/private/target_metadata.cpp](../src/unreal/private/target_metadata.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/target_metadata.cpp#L1) | ` file ` | file-lines | 517 | 300 |
| [201](../src/unreal/private/target_metadata.cpp#L201) | ` dh::unreal_target_metadata::namespace_definition::read_attribute(Tokens, std::string_view, TargetRules) ` | function-lines | 44 | 40 |
| [361](../src/unreal/private/target_metadata.cpp#L361) | ` dh::unreal_target_metadata::namespace_definition::RuleBody::read_assignment(Tokens, std::string_view) ` | complexity | 13 | 10 |
| [361](../src/unreal/private/target_metadata.cpp#L361) | ` dh::unreal_target_metadata::namespace_definition::RuleBody::read_assignment(Tokens, std::string_view) ` | function-lines | 43 | 40 |
| [405](../src/unreal/private/target_metadata.cpp#L405) | ` dh::unreal_target_metadata::namespace_definition::read_rule_body(Tokens, TargetRules) ` | complexity | 13 | 10 |
| [405](../src/unreal/private/target_metadata.cpp#L405) | ` dh::unreal_target_metadata::namespace_definition::read_rule_body(Tokens, TargetRules) ` | function-lines | 41 | 40 |
| [447](../src/unreal/private/target_metadata.cpp#L447) | ` dh::unreal_target_metadata::namespace_definition::read_rules(std::string_view, std::string_view) ` | function-lines | 48 | 40 |

### [src/unreal/private/targets.cpp](../src/unreal/private/targets.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/targets.cpp#L1) | ` file ` | file-lines | 593 | 300 |
| [96](../src/unreal/private/targets.cpp#L96) | ` dh::namespace_definition::check_installed(BuildSpecification, EngineEvidence, fs::path, NativePlatform, UnrealProjectKind) ` | complexity | 13 | 10 |
| [96](../src/unreal/private/targets.cpp#L96) | ` dh::namespace_definition::check_installed(BuildSpecification, EngineEvidence, fs::path, NativePlatform, UnrealProjectKind) ` | function-lines | 56 | 40 |
| [185](../src/unreal/private/targets.cpp#L185) | ` dh::namespace_definition::select_native(BuildSpecification, ProjectEvidence, UnrealBuildDistribution) ` | complexity | 12 | 10 |
| [185](../src/unreal/private/targets.cpp#L185) | ` dh::namespace_definition::select_native(BuildSpecification, ProjectEvidence, UnrealBuildDistribution) ` | function-lines | 61 | 40 |
| [284](../src/unreal/private/targets.cpp#L284) | ` dh::namespace_definition::inspect_cook_editor(BuildSpecification, EngineEvidence, fs::path, NativePlatform, ProjectEvidence, StockTargets) ` | function-lines | 41 | 40 |
| [347](../src/unreal/private/targets.cpp#L347) | ` dh::namespace_definition::inspect_variant(BuildSpecification, HostTarget, EngineEvidence, fs::path, NativePlatform, ProjectEvidence, StockTargets, std::string_view) ` | complexity | 13 | 10 |
| [347](../src/unreal/private/targets.cpp#L347) | ` dh::namespace_definition::inspect_variant(BuildSpecification, HostTarget, EngineEvidence, fs::path, NativePlatform, ProjectEvidence, StockTargets, std::string_view) ` | function-lines | 54 | 40 |
| [451](../src/unreal/private/targets.cpp#L451) | ` dh::discover_unreal_targets(fs::path, fs::path, HostTarget, bool, source_control::EngineImport, source_control::InspectEngine) ` | function-lines | 91 | 40 |
| [543](../src/unreal/private/targets.cpp#L543) | ` dh::UnrealTargetDiscovery::qualify(BuildSpecification) ` | function-lines | 50 | 40 |

### [src/unreal/private/tool_commands.cpp](../src/unreal/private/tool_commands.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [38](../src/unreal/private/tool_commands.cpp#L38) | ` dh::unreal_detail::build_arguments(UnrealTools, ResolvedBuild, HostTarget, fs::path, fs::path) ` | function-lines | 43 | 40 |
| [140](../src/unreal/private/tool_commands.cpp#L140) | ` dh::unreal_detail::package_variant_arguments(ResolvedBuild, HostTarget, fs::path, fs::path, fs::path) ` | complexity | 11 | 10 |
| [140](../src/unreal/private/tool_commands.cpp#L140) | ` dh::unreal_detail::package_variant_arguments(ResolvedBuild, HostTarget, fs::path, fs::path, fs::path) ` | function-lines | 69 | 40 |

### [src/unreal/private/tool_launch.cpp](../src/unreal/private/tool_launch.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/tool_launch.cpp#L1) | ` file ` | file-lines | 330 | 300 |
| [113](../src/unreal/private/tool_launch.cpp#L113) | ` dh::namespace_definition::run_source_setup_action(EngineSetupAction, fs::path, fs::path, fs::path, fs::path, UnrealProcessContext) ` | function-lines | 41 | 40 |
| [155](../src/unreal/private/tool_launch.cpp#L155) | ` dh::namespace_definition::run_source_setup_actions(fs::path, fs::path, fs::path, UnrealProcessContext, std::span<const EngineSetupAction>, std::vector<EngineSetupAction>, auto) ` | function-lines | 73 | 40 |
| [255](../src/unreal/private/tool_launch.cpp#L255) | ` dh::namespace_definition::prepare_source_actions(UnrealEngineLifecycle, fs::path, UnrealProcessContext, std::span<const EngineSetupAction>, auto) ` | function-lines | 43 | 40 |

### [src/unreal/private/ugs_editor_build_windows.cpp](../src/unreal/private/ugs_editor_build_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/unreal/private/ugs_editor_build_windows.cpp#L1) | ` file ` | file-lines | 457 | 300 |
| [82](../src/unreal/private/ugs_editor_build_windows.cpp#L82) | ` dh::unreal_detail::namespace_definition::graph(ResolvedBuild, ResolvedEditorBundle, EditorSourceEvidence, fs::path, fs::path) ` | function-lines | 81 | 40 |
| [167](../src/unreal/private/ugs_editor_build_windows.cpp#L167) | ` dh::unreal_detail::namespace_definition::materialize_editor_source(fs::path, fs::path, std::function<Result<void>()>) ` | complexity | 13 | 10 |
| [167](../src/unreal/private/ugs_editor_build_windows.cpp#L167) | ` dh::unreal_detail::namespace_definition::materialize_editor_source(fs::path, fs::path, std::function<Result<void>()>) ` | function-lines | 71 | 40 |
| [290](../src/unreal/private/ugs_editor_build_windows.cpp#L290) | ` dh::unreal_detail::namespace_definition::run_editor_graph(fs::path, fs::path, fs::path, fs::path, fs::path, ResolvedBuild, ResolvedEditorBundle, EditorSourceEvidence, UnrealProcessContext) ` | complexity | 11 | 10 |
| [290](../src/unreal/private/ugs_editor_build_windows.cpp#L290) | ` dh::unreal_detail::namespace_definition::run_editor_graph(fs::path, fs::path, fs::path, fs::path, fs::path, ResolvedBuild, ResolvedEditorBundle, EditorSourceEvidence, UnrealProcessContext) ` | function-lines | 77 | 40 |
| [390](../src/unreal/private/ugs_editor_build_windows.cpp#L390) | ` dh::unreal_detail::build_ugs_editor(fs::path, fs::path, ResolvedBuild, ResolvedEditorBundle, fs::path, UnrealProcessContext, std::function<Result<void>()>, source_control::InspectBoundEditor) ` | complexity | 15 | 10 |
| [390](../src/unreal/private/ugs_editor_build_windows.cpp#L390) | ` dh::unreal_detail::build_ugs_editor(fs::path, fs::path, ResolvedBuild, ResolvedEditorBundle, fs::path, UnrealProcessContext, std::function<Result<void>()>, source_control::InspectBoundEditor) ` | function-lines | 66 | 40 |

### [src/unreal/private/ugs_tools_windows.cpp](../src/unreal/private/ugs_tools_windows.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [36](../src/unreal/private/ugs_tools_windows.cpp#L36) | ` dh::unreal_detail::prepare_ugs_dependencies(fs::path, fs::path, fs::path, UnrealProcessContext) ` | complexity | 13 | 10 |
| [36](../src/unreal/private/ugs_tools_windows.cpp#L36) | ` dh::unreal_detail::prepare_ugs_dependencies(fs::path, fs::path, fs::path, UnrealProcessContext) ` | function-lines | 53 | 40 |
| [90](../src/unreal/private/ugs_tools_windows.cpp#L90) | ` dh::unreal_detail::publish_ugs_application_tools(fs::path, fs::path, fs::path, std::string, UnrealProcessContext) ` | complexity | 15 | 10 |
| [90](../src/unreal/private/ugs_tools_windows.cpp#L90) | ` dh::unreal_detail::publish_ugs_application_tools(fs::path, fs::path, fs::path, std::string, UnrealProcessContext) ` | function-lines | 91 | 40 |

### [tests/unreal_test/private/adapter_test.cpp](../tests/unreal_test/private/adapter_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../tests/unreal_test/private/adapter_test.cpp#L1) | ` file ` | file-lines | 546 | 300 |
| [75](../tests/unreal_test/private/adapter_test.cpp#L75) | ` tests::namespace_definition::verify_perforce_publication_revisions(std::filesystem::path, std::filesystem::path, std::filesystem::path, std::string, dh::artifacts::ZipExport, dh::artifacts::ArchiveVersion) ` | function-lines | 57 | 40 |
| [159](../tests/unreal_test/private/adapter_test.cpp#L159) | ` tests::UnrealTests::PerforceArchivePublicationCommitsAndReusesRealServerRevisions() ` | function-lines | 44 | 40 |
| [285](../tests/unreal_test/private/adapter_test.cpp#L285) | ` tests::UnrealTests::IoStoreAndPakAgreeOnPluginMountAndMapIdentity() ` | function-lines | 42 | 40 |

### [tests/unreal_test/private/environment_test.cpp](../tests/unreal_test/private/environment_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../tests/unreal_test/private/environment_test.cpp#L1) | ` file ` | file-lines | 432 | 300 |
| [70](../tests/unreal_test/private/environment_test.cpp#L70) | ` tests::UnrealEnvironmentTests::ResolvesExactAuditedWin64BuildAndToolchainPins() ` | function-lines | 42 | 40 |
| [113](../tests/unreal_test/private/environment_test.cpp#L113) | ` tests::UnrealEnvironmentTests::ValidationRequiresEachLaunchToolWithoutTheDotnetSdk() ` | function-lines | 42 | 40 |
| [295](../tests/unreal_test/private/environment_test.cpp#L295) | ` tests::UnrealEnvironmentTests::NetFxObservesPreferredAutoSdkThenPreferredRegistryBeforeNumericFallback() ` | function-lines | 44 | 40 |
| [381](../tests/unreal_test/private/environment_test.cpp#L381) | ` tests::UnrealEnvironmentTests::UsesInjectedGitAndAttestedPerforceEngineIdentity() ` | function-lines | 50 | 40 |

### [tests/unreal_test/private/operation_test.cpp](../tests/unreal_test/private/operation_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../tests/unreal_test/private/operation_test.cpp#L1) | ` file ` | file-lines | 427 | 300 |
| [64](../tests/unreal_test/private/operation_test.cpp#L64) | ` tests::UnrealOperationTests::PackageSourceRevalidationRejectsChangedObservationsAndKeepsOrdinaryPolicy() ` | function-lines | 52 | 40 |
| [137](../tests/unreal_test/private/operation_test.cpp#L137) | ` tests::UnrealOperationTests::StrictProductCarriesPackageSourceAndEngineIdentity() ` | complexity | 12 | 10 |
| [137](../tests/unreal_test/private/operation_test.cpp#L137) | ` tests::UnrealOperationTests::StrictProductCarriesPackageSourceAndEngineIdentity() ` | function-lines | 44 | 40 |
| [182](../tests/unreal_test/private/operation_test.cpp#L182) | ` tests::UnrealOperationTests::EditorBuildRejectsAbsentSummaryAndStaleEvidenceBeforeMaterializing() ` | function-lines | 45 | 40 |
| [346](../tests/unreal_test/private/operation_test.cpp#L346) | ` tests::UnrealOperationTests::LowersUnrealPackagingDeterministicallyWithoutWriting() ` | function-lines | 44 | 40 |

### [tests/unreal_test/private/targets_test.cpp](../tests/unreal_test/private/targets_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../tests/unreal_test/private/targets_test.cpp#L1) | ` file ` | file-lines | 590 | 300 |
| [162](../tests/unreal_test/private/targets_test.cpp#L162) | ` tests::UnrealTargetTests::InspectsCheckoutAndIndependentSourceToolReadiness() ` | function-lines | 56 | 40 |
| [295](../tests/unreal_test/private/targets_test.cpp#L295) | ` tests::UnrealTargetTests::ContentOnlyUsesVerifiedStockReceipt() ` | function-lines | 41 | 40 |
| [337](../tests/unreal_test/private/targets_test.cpp#L337) | ` tests::UnrealTargetTests::DistinguishesMissingAmbiguousAndUninterpretedTargetRules() ` | function-lines | 45 | 40 |
| [498](../tests/unreal_test/private/targets_test.cpp#L498) | ` tests::UnrealTargetTests::ReadsExactLauncherInstallationsWhenRequested() ` | complexity | 12 | 10 |
| [498](../tests/unreal_test/private/targets_test.cpp#L498) | ` tests::UnrealTargetTests::ReadsExactLauncherInstallationsWhenRequested() ` | function-lines | 91 | 40 |


## Workflow

### [src/workflow/private/capabilities.cpp](../src/workflow/private/capabilities.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [8](../src/workflow/private/capabilities.cpp#L8) | ` dh::capability_name(Capability) ` | complexity | 11 | 10 |
| [53](../src/workflow/private/capabilities.cpp#L53) | ` dh::workflow_detail::operation_capability(Operation) ` | complexity | 11 | 10 |
| [78](../src/workflow/private/capabilities.cpp#L78) | ` dh::workflow_detail::step_capabilities(Step) ` | complexity | 12 | 10 |
| [117](../src/workflow/private/capabilities.cpp#L117) | ` dh::workflow_detail::require_step_capabilities(Step, EngineAdapter, ResolvedStep) ` | function-lines | 54 | 40 |

### [src/workflow/private/eligibility.cpp](../src/workflow/private/eligibility.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/workflow/private/eligibility.cpp#L1) | ` file ` | file-lines | 579 | 300 |
| [112](../src/workflow/private/eligibility.cpp#L112) | ` dh::workflow_detail::resolve_publication(PlanStepContext, ResolvedStep) ` | complexity | 13 | 10 |
| [112](../src/workflow/private/eligibility.cpp#L112) | ` dh::workflow_detail::resolve_publication(PlanStepContext, ResolvedStep) ` | function-lines | 76 | 40 |
| [304](../src/workflow/private/eligibility.cpp#L304) | ` dh::workflow_detail::namespace_definition::validate_publication(Definition, std::vector<Step>, size_t, Step, HostTarget, PlanningPolicy) ` | function-lines | 44 | 40 |
| [439](../src/workflow/private/eligibility.cpp#L439) | ` dh::workflow_detail::validate_workflow_steps(Definition, std::vector<Step>, HostTarget, PlanningPolicy) ` | complexity | 15 | 10 |
| [439](../src/workflow/private/eligibility.cpp#L439) | ` dh::workflow_detail::validate_workflow_steps(Definition, std::vector<Step>, HostTarget, PlanningPolicy) ` | function-lines | 76 | 40 |
| [519](../src/workflow/private/eligibility.cpp#L519) | ` dh::validate_bindings(Definition, HostTarget, PlanningPolicy) ` | function-lines | 59 | 40 |

### [src/workflow/private/environment_requirements.cpp](../src/workflow/private/environment_requirements.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/workflow/private/environment_requirements.cpp#L1) | ` file ` | file-lines | 439 | 300 |
| [180](../src/workflow/private/environment_requirements.cpp#L180) | ` dh::workflow_detail::namespace_definition::report_version_conflict(Definition, environment::RecipeId, environment::VersionConflict) ` | function-lines | 51 | 40 |
| [284](../src/workflow/private/environment_requirements.cpp#L284) | ` dh::workflow_detail::namespace_definition::evaluate_missing(PlannedDependency, EnvironmentPlan, bool, bool, PlanningOptions) ` | complexity | 12 | 10 |
| [284](../src/workflow/private/environment_requirements.cpp#L284) | ` dh::workflow_detail::namespace_definition::evaluate_missing(PlannedDependency, EnvironmentPlan, bool, bool, PlanningOptions) ` | function-lines | 66 | 40 |

### [src/workflow/private/package_binding.cpp](../src/workflow/private/package_binding.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../src/workflow/private/package_binding.cpp#L1) | ` file ` | file-lines | 476 | 300 |
| [48](../src/workflow/private/package_binding.cpp#L48) | ` dh::build_context_value(BuildContextVariable, std::string_view, build::Identity, PackageNamingEvidence) ` | complexity | 13 | 10 |
| [212](../src/workflow/private/package_binding.cpp#L212) | ` dh::workflow_detail::resolve_package_name(Step, EngineResource, ResolvedBuild, PackageNamingRules, PackageNamingEvidence, ResolvedPackageOptions) ` | complexity | 12 | 10 |
| [212](../src/workflow/private/package_binding.cpp#L212) | ` dh::workflow_detail::resolve_package_name(Step, EngineResource, ResolvedBuild, PackageNamingRules, PackageNamingEvidence, ResolvedPackageOptions) ` | function-lines | 99 | 40 |
| [405](../src/workflow/private/package_binding.cpp#L405) | ` dh::workflow_detail::bind_package(Definition, PackageOptions) ` | complexity | 15 | 10 |
| [405](../src/workflow/private/package_binding.cpp#L405) | ` dh::workflow_detail::bind_package(Definition, PackageOptions) ` | function-lines | 68 | 40 |

### [src/workflow/private/planning.cpp](../src/workflow/private/planning.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [61](../src/workflow/private/planning.cpp#L61) | ` dh::namespace_definition::complete_step(PlanStepContext, ResolvedStep, PlanningOptions) ` | complexity | 15 | 10 |
| [61](../src/workflow/private/planning.cpp#L61) | ` dh::namespace_definition::complete_step(PlanStepContext, ResolvedStep, PlanningOptions) ` | function-lines | 76 | 40 |
| [206](../src/workflow/private/planning.cpp#L206) | ` dh::workflow_detail::PlanBuilder::build(Definition, std::string_view, std::span<const EngineAdapter>, HostTarget, PlanningOptions) ` | complexity | 12 | 10 |
| [206](../src/workflow/private/planning.cpp#L206) | ` dh::workflow_detail::PlanBuilder::build(Definition, std::string_view, std::span<const EngineAdapter>, HostTarget, PlanningOptions) ` | function-lines | 69 | 40 |

### [src/workflow/private/planning_context.hpp](../src/workflow/private/planning_context.hpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [21](../src/workflow/private/planning_context.hpp#L21) | ` dh::workflow_detail::fail_reference(Definition, SymbolKind, std::string_view, SourceLocation, auto) ` | function-lines | 53 | 40 |

### [src/workflow/private/step_resolution.cpp](../src/workflow/private/step_resolution.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [65](../src/workflow/private/step_resolution.cpp#L65) | ` dh::workflow_detail::resolve_step(PlanStepContext) ` | complexity | 13 | 10 |
| [65](../src/workflow/private/step_resolution.cpp#L65) | ` dh::workflow_detail::resolve_step(PlanStepContext) ` | function-lines | 69 | 40 |

### [tests/workflow_test/private/environment_requirements_test.cpp](../tests/workflow_test/private/environment_requirements_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [38](../tests/workflow_test/private/environment_requirements_test.cpp#L38) | ` tests::WorkflowEnvironmentTests::PreparationRequiresSetupAndOnlyDefersMissingDependencies() ` | function-lines | 46 | 40 |
| [85](../tests/workflow_test/private/environment_requirements_test.cpp#L85) | ` tests::WorkflowEnvironmentTests::ManagedMachineInstallPreventsAnyPlanExecution() ` | function-lines | 79 | 40 |

### [tests/workflow_test/private/planning_test.cpp](../tests/workflow_test/private/planning_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../tests/workflow_test/private/planning_test.cpp#L1) | ` file ` | file-lines | 363 | 300 |
| [91](../tests/workflow_test/private/planning_test.cpp#L91) | ` tests::WorkflowTests::HarborEditionsResolveTheSameWorkflow() ` | function-lines | 99 | 40 |
| [257](../tests/workflow_test/private/planning_test.cpp#L257) | ` tests::WorkflowTests::PassesOrderedQualifiedStepsAndExactSpecsToEnvironmentInspection() ` | function-lines | 48 | 40 |

### [tests/workflow_test/private/publication_test.cpp](../tests/workflow_test/private/publication_test.cpp)

| Line | Scope | Metric | Observed | Preferred |
| ---: | --- | --- | ---: | ---: |
| [1](../tests/workflow_test/private/publication_test.cpp#L1) | ` file ` | file-lines | 433 | 300 |
| [94](../tests/workflow_test/private/publication_test.cpp#L94) | ` tests::WorkflowPublicationTests::ContentPolicyRequiresScenesAndStopsAfterFailedPackage() ` | function-lines | 45 | 40 |
| [168](../tests/workflow_test/private/publication_test.cpp#L168) | ` tests::WorkflowPublicationTests::UsesNamingRulesAndCarriesTheSameTypedSourceEvidenceAcrossPlans() ` | function-lines | 41 | 40 |
| [321](../tests/workflow_test/private/publication_test.cpp#L321) | ` tests::WorkflowPublicationTests::EachPublishCarriesTheNearestStrictPackageIdentity() ` | function-lines | 59 | 40 |
| [381](../tests/workflow_test/private/publication_test.cpp#L381) | ` tests::WorkflowPublicationTests::ResolvesAndExecutesIndependentPackageSelectionsAcrossResources() ` | function-lines | 51 | 40 |
