# CPP-08 native exception sites

Base `31888fa394cc47081353c59fd0efc2dcc01852e9`. [Method, boundaries and migration decisions](cpp-08-exception-audit.md).

| Tracked native tree | Throw / rethrow | Catch | Try | Noexcept | Files with sites |
| --- | ---: | ---: | ---: | ---: | ---: |
| `src` | 738 | 84 | 72 | 13 | 147 |
| `tests` | 17 | 17 | 17 | 0 | 20 |

## Production by domain

| Domain and migration | Throw / rethrow | Catch | Try | Noexcept | Files with sites |
| --- | ---: | ---: | ---: | ---: | ---: |
| application / CPP-12 | 52 | 3 | 3 | 0 | 5 |
| artifacts / CPP-11 | 66 | 1 | 1 | 0 | 15 |
| build_specification / CPP-09 | 13 | 0 | 0 | 0 | 1 |
| cli / CPP-12 | 9 | 3 | 1 | 0 | 2 |
| content_policy / CPP-09 | 1 | 0 | 0 | 0 | 1 |
| content_policy_contracts / CPP-09 | 1 | 0 | 0 | 0 | 1 |
| darkhephy / CPP-12 | 49 | 6 | 6 | 0 | 14 |
| directory / CPP-11 | 26 | 6 | 6 | 0 | 3 |
| engine_contracts / CPP-11 | 1 | 0 | 0 | 0 | 1 |
| environment / CPP-10 | 1 | 2 | 2 | 0 | 1 |
| environment_contracts / CPP-10 | 6 | 0 | 0 | 0 | 1 |
| execution / CPP-12 | 5 | 1 | 1 | 0 | 1 |
| git / CPP-10 | 11 | 1 | 1 | 0 | 1 |
| http / CPP-11 | 23 | 0 | 0 | 0 | 3 |
| language / CPP-09 | 25 | 0 | 0 | 0 | 9 |
| models / CPP-09 | 4 | 0 | 0 | 1 | 3 |
| perforce / CPP-10 | 13 | 10 | 6 | 0 | 8 |
| platform_contracts / CPP-10 | 17 | 2 | 2 | 4 | 4 |
| platform_services / CPP-10 | 45 | 1 | 1 | 7 | 9 |
| provisioning / CPP-10 | 88 | 16 | 11 | 1 | 13 |
| source_evidence / CPP-10 | 2 | 0 | 0 | 0 | 2 |
| syntax / CPP-09 | 6 | 0 | 0 | 0 | 4 |
| ugs / CPP-11 | 29 | 0 | 0 | 0 | 4 |
| unreal / CPP-11 | 198 | 29 | 28 | 0 | 32 |
| workflow / CPP-09 | 47 | 3 | 3 | 0 | 9 |

## Sites by file

### src/application/private/definition_files.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/private/definition_files.cpp) · application / CPP-12 · 6 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::application::init(InitRequest, InitFiles)` | [30](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/private/definition_files.cpp#L30), [37](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/private/definition_files.cpp#L37), [45](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/private/definition_files.cpp#L45), [50](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/private/definition_files.cpp#L50) | — | — | — | `std::invalid_argument`, `std::runtime_error` |
| `dh::application::ugs_config(UgsConfigRequest, UgsConfigPorts)` | [73](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/private/definition_files.cpp#L73), [78](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/private/definition_files.cpp#L78) | — | — | — | `std::runtime_error` |

### src/application/private/workflow_use_cases.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/private/workflow_use_cases.cpp) · application / CPP-12 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::application::run(WorkflowRequest, bool, WorkflowPorts, ExecutionPort)` | [142](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/private/workflow_use_cases.cpp#L142) | — | — | — | `std::runtime_error` |

### src/application/public/publication_planning.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_planning.hpp) · application / CPP-12 · 5 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::production::planning::select_editor_bundle(Definition, std::span<const Step>, size_t, HostTarget)` | [49](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_planning.hpp#L49), [58](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_planning.hpp#L58) | — | — | — | `std::invalid_argument` |
| `dh::production::planning::bind_archive(Definition, std::span<const Step>, size_t, HostTarget, std::string)` | [80](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_planning.hpp#L80), [105](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_planning.hpp#L105) | — | — | — | `std::invalid_argument` |
| `dh::production::planning::validate_independent_archive(Definition, std::span<const Step>, size_t, HostTarget)` | [120](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_planning.hpp#L120) | — | — | — | `std::invalid_argument` |

### src/application/public/publication_policy.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp) · application / CPP-12 · 24 throw, 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::production::OperatorProfile::current()` | [71](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L71), [77](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L77) | — | — | — | `std::invalid_argument` |
| `dh::production::http_metadata(HttpBody, artifacts::Manifest, PackageNamingRules)` | [122](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L122) | — | — | — | `std::runtime_error` |
| `dh::production::http_metadata::(const T &value) -> std::string (lambda at 130)` | [157](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L157) | — | — | — | `std::logic_error` |
| `dh::production::PublicationAuthorization::verify_step_scope(std::string, Grant, std::string)` | [244](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L244) | — | — | — | `std::invalid_argument` |
| `dh::production::PublicationAuthorization::authorize_http_secret(std::string_view, std::string, std::string)` | [256](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L256), [266](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L266) | — | — | — | `std::invalid_argument` |
| `dh::production::PublicationAuthorization::verify_receipt_root(HttpGrant)` | [276](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L276), [284](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L284) | — | — | — | `std::invalid_argument` |
| `dh::production::PublicationAuthorization::authorize_http(StoreResource, std::string)` | [295](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L295), [304](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L304) | — | — | — | `std::invalid_argument` |
| `dh::production::PublicationAuthorization::authorize_smb(StoreResource, std::string, fs::path, bool)` | [325](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L325), [331](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L331), [338](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L338), [348](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L348) | — | — | — | `std::invalid_argument` |
| `dh::production::PublicationAuthorization::verify_smb_root(StoreResource, std::string, fs::path)` | [362](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L362) | — | — | — | `std::invalid_argument` |
| `dh::production::PublicationAuthorization::resolve_directory(StoreResource, std::string, fs::path, Destinations)` | [382](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L382), [392](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L392) | — | — | — | `std::invalid_argument` |
| `dh::production::PublicationAuthorization::authorize_directory(StoreResource, std::string, Destinations)` | [407](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L407), [413](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L413), [426](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L426), [437](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L437), [441](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L441) | [432](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L432) | [417](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L417) | — | `std::invalid_argument`, `(const std::invalid_argument &error)`, `rethrow` |
| `dh::production::publication_destinations(fs::path, Definition, OperatorProfile, ResolvedPlan, bool)` | [469](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/publication_policy.hpp#L469) | — | — | — | `std::invalid_argument` |

### src/application/public/secret_access.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp) · application / CPP-12 · 16 throw, 2 catch, 2 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::production::&verify_secret_grant(const auto &access, const fs::path &actual, std::string_view workflow, size_t index, const SecretBinding &binding)` | [49](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L49), [55](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L55), [64](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L64) | — | — | — | `std::invalid_argument` |
| `dh::production::secret_invocation(OperatorProfile, fs::path, std::string_view, size_t, SecretBinding)` | [80](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L80), [86](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L86), [95](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L95), [100](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L100) | — | — | — | `std::invalid_argument` |
| `dh::production::consume_secret(OperatorProfile, fs::path, std::string_view, size_t, SecretBinding, platform::ProcessContext)` | [115](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L115), [120](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L120), [149](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L149), [154](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L154), [159](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L159) | [147](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L147) | [125](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L125) | — | `std::invalid_argument`, `(const std::exception &)`, `std::runtime_error` |
| `dh::production::private_credential(SecretInvocation, SecretProvider, std::string_view, PrivateCredentialResponse, platform::ProcessContext)` | [209](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L209), [214](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L214), [219](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L219) | [212](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L212) | [186](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L186) | — | `std::runtime_error`, `(const std::exception &)` |
| `dh::production::logon_smb(OperatorProfile, fs::path, std::string_view, size_t, SecretBinding, platform::ProcessContext)` | [233](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/application/public/secret_access.hpp#L233) | — | — | — | `std::invalid_argument` |

### src/artifacts/private/destination_paths.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/destination_paths.cpp) · artifacts / CPP-11 · 5 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::check_artifact_directories(fs::path, bool)` | [27](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/destination_paths.cpp#L27) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::authorize_destination(fs::path, fs::path, std::string_view)` | [78](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/destination_paths.cpp#L78), [84](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/destination_paths.cpp#L84), [97](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/destination_paths.cpp#L97) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::resolve_destination(fs::path, fs::path, std::string_view)` | [114](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/destination_paths.cpp#L114) | — | — | — | `std::invalid_argument` |

### src/artifacts/private/editor_archive.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/editor_archive.cpp) · artifacts / CPP-11 · 5 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::ToolBundleStage::qualify(Manifest, std::filesystem::path)` | [16](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/editor_archive.cpp#L16) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::editor_archive_version(VerifiedEditorArchive, std::function<void()>)` | [57](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/editor_archive.cpp#L57) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::editor_archive_version(Manifest, ZipExport)` | [70](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/editor_archive.cpp#L70) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::archive_update(ArchiveVersion, std::optional<ArchiveVersion>)` | [101](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/editor_archive.cpp#L101), [113](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/editor_archive.cpp#L113) | — | — | — | `std::invalid_argument` |

### src/artifacts/private/file_readback_posix.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/file_readback_posix.cpp) · artifacts / CPP-11 · 3 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::require_artifact_host(char)` | [8](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/file_readback_posix.cpp#L8) | — | — | — | `std::runtime_error` |
| `dh::artifacts::hash_artifact_text(std::string_view, char)` | [14](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/file_readback_posix.cpp#L14) | — | — | — | `std::runtime_error` |
| `dh::artifacts::measure(std::filesystem::path, std::function<void()>)` | [21](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/file_readback_posix.cpp#L21) | — | — | — | `std::runtime_error` |

### src/artifacts/private/file_readback_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/file_readback_windows.cpp) · artifacts / CPP-11 · 4 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::verify_artifact_tree(fs::path, fs::path, FileInventory, std::function<void()>)` | [82](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/file_readback_windows.cpp#L82), [94](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/file_readback_windows.cpp#L94), [102](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/file_readback_windows.cpp#L102) | — | — | — | `std::runtime_error` |
| `dh::artifacts::sha256(std::string_view)` | [149](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/file_readback_windows.cpp#L149) | — | — | — | `std::invalid_argument` |

### src/artifacts/private/inventory.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/inventory.cpp) · artifacts / CPP-11 · 3 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::validate_inventory(FileInventory)` | [27](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/inventory.cpp#L27), [37](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/inventory.cpp#L37), [52](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/inventory.cpp#L52) | — | — | — | `std::invalid_argument` |

### src/artifacts/private/manifest_validation.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/manifest_validation.cpp) · artifacts / CPP-11 · 6 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::namespace_definition::validate_source(Origin)` | [14](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/manifest_validation.cpp#L14), [32](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/manifest_validation.cpp#L32) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::namespace_definition::validate_engine_import(Origin)` | [47](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/manifest_validation.cpp#L47) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::namespace_definition::validate_ugs_provenance (lambda at 71)` | [72](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/manifest_validation.cpp#L72) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::namespace_definition::validate_build(Manifest)` | [104](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/manifest_validation.cpp#L104) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::namespace_definition::validate_qualification(Manifest)` | [128](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/manifest_validation.cpp#L128) | — | — | — | `std::invalid_argument` |

### src/artifacts/private/product_catalog.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/product_catalog.cpp) · artifacts / CPP-11 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::default_logical_name(ProductDescriptor, Origin)` | [17](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/product_catalog.cpp#L17) | — | — | — | `std::invalid_argument` |

### src/artifacts/private/product_names.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/product_names.cpp) · artifacts / CPP-11 · 6 throw, 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::validate_path_component(std::string_view)` | [56](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/product_names.cpp#L56), [64](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/product_names.cpp#L64) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::validate_logical_name(std::string_view)` | [77](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/product_names.cpp#L77), [82](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/product_names.cpp#L82), [91](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/product_names.cpp#L91), [97](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/product_names.cpp#L97) | [75](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/product_names.cpp#L75) | [71](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/product_names.cpp#L71) | — | `(const std::invalid_argument &)`, `std::invalid_argument` |

### src/artifacts/private/publication.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/publication.cpp) · artifacts / CPP-11 · 5 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::namespace_definition::validate_publishable_game(Manifest)` | [22](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/publication.cpp#L22), [27](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/publication.cpp#L27) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::publish_verified(PublicationProvider, PublicationRequest, VerifiedProduct, std::function<void()>, std::function<void()>)` | [41](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/publication.cpp#L41), [51](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/publication.cpp#L51), [57](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/publication.cpp#L57) | — | — | — | `std::invalid_argument`, `std::runtime_error` |

### src/artifacts/private/receipts.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/receipts.cpp) · artifacts / CPP-11 · 7 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::editor_bundle_receipt(VerifiedProduct, ZipExport)` | [15](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/receipts.cpp#L15) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::raw_drop_receipt(std::string_view, Manifest, bool)` | [48](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/receipts.cpp#L48) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::ArchiveDropReceipt::predecessor(std::string_view, std::string_view)` | [86](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/receipts.cpp#L86), [102](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/receipts.cpp#L102) | — | — | — | `std::runtime_error` |
| `dh::artifacts::require_receipt_match(std::string_view, std::string_view, std::string_view)` | [144](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/receipts.cpp#L144) | — | — | — | `std::runtime_error` |
| `dh::artifacts::verify_archive_replay::(const auto &path) (lambda at 159)` | [162](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/receipts.cpp#L162) | — | — | — | `std::runtime_error` |
| `dh::artifacts::verify_archive_replay(ArchiveDropReceipt, FileEvidence, ArchiveReplayReadback, std::filesystem::path, std::filesystem::path)` | [167](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/receipts.cpp#L167) | — | — | — | `std::runtime_error` |

### src/artifacts/private/verified_product.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/verified_product.cpp) · artifacts / CPP-11 · 3 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::product_name(ProductDescriptor)` | [19](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/verified_product.cpp#L19) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::source_provider_name(SourceProvider)` | [41](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/verified_product.cpp#L41) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::VerifiedProduct::verify_content_report(std::function<void()>)` | [67](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/verified_product.cpp#L67) | — | — | — | `std::runtime_error` |

### src/artifacts/private/zip_entry.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_entry.cpp) · artifacts / CPP-11 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::EntryDigest::verify(FileEvidence, std::string_view)` | [47](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_entry.cpp#L47) | — | — | — | `std::runtime_error` |

### src/artifacts/private/zip_posix.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_posix.cpp) · artifacts / CPP-11 · 3 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::verify_zip(fs::path, FileInventory, std::function<void()>)` | [21](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_posix.cpp#L21) | — | — | — | `std::runtime_error` |
| `dh::artifacts::verify_zip_export(fs::path, Manifest, FileEvidence, std::function<void()>)` | [31](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_posix.cpp#L31) | — | — | — | `std::runtime_error` |
| `dh::artifacts::export_zip(VerifiedProduct, fs::path, std::function<void()>)` | [40](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_posix.cpp#L40) | — | — | — | `std::runtime_error` |

### src/artifacts/private/zip_verification.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_verification.cpp) · artifacts / CPP-11 · 3 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::namespace_definition::ZipReader::expect(ZipRecord)` | [28](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_verification.cpp#L28) | — | — | — | `std::runtime_error` |
| `dh::artifacts::verify_archive_bytes(ZipInput, ZipHashes, FileInventory, std::function<void()>)` | [76](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_verification.cpp#L76), [86](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_verification.cpp#L86) | — | — | — | `std::runtime_error` |

### src/artifacts/private/zip_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_windows.cpp) · artifacts / CPP-11 · 11 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::namespace_definition::read_exact(File, fs::path, std::span<unsigned char>)` | [35](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_windows.cpp#L35) | — | — | — | `std::runtime_error` |
| `dh::artifacts::namespace_definition::require_eof(File, fs::path)` | [44](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_windows.cpp#L44) | — | — | — | `std::runtime_error` |
| `dh::artifacts::namespace_definition::check_zip_name_lengths(FileInventory)` | [54](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_windows.cpp#L54) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::namespace_definition::check_zip_stage(fs::path, FileInventory, DirectoryPins, std::function<void()>)` | [83](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_windows.cpp#L83), [91](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_windows.cpp#L91) | — | — | — | `std::runtime_error` |
| `dh::artifacts::namespace_definition::zip_temporary_path(fs::path)` | [216](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_windows.cpp#L216) | — | — | — | `std::runtime_error` |
| `dh::artifacts::verify_zip_export(fs::path, Manifest, FileEvidence, std::function<void()>)` | [283](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_windows.cpp#L283), [294](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_windows.cpp#L294) | — | — | — | `std::invalid_argument`, `std::runtime_error` |
| `dh::artifacts::export_zip(VerifiedProduct, fs::path, std::function<void()>)` | [320](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_windows.cpp#L320), [327](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_windows.cpp#L327), [333](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/artifacts/private/zip_windows.cpp#L333) | — | — | — | `std::invalid_argument`, `std::runtime_error` |

### src/build_specification/private/specification.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/build_specification/private/specification.cpp) · build_specification / CPP-09 · 13 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::build::namespace_definition::native_platform(HostTarget)` | [24](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/build_specification/private/specification.cpp#L24) | — | — | — | `std::invalid_argument` |
| `dh::build::native_architecture(TargetPlatform)` | [47](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/build_specification/private/specification.cpp#L47) | — | — | — | `std::invalid_argument` |
| `dh::build::architecture_name(Architecture)` | [60](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/build_specification/private/specification.cpp#L60) | — | — | — | `std::invalid_argument` |
| `dh::build::role_name(BuildRole)` | [79](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/build_specification/private/specification.cpp#L79) | — | — | — | `std::invalid_argument` |
| `dh::build::configuration_name(BuildConfiguration)` | [106](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/build_specification/private/specification.cpp#L106) | — | — | — | `std::invalid_argument` |
| `dh::build::platform_name(TargetPlatform)` | [121](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/build_specification/private/specification.cpp#L121) | — | — | — | `std::invalid_argument` |
| `dh::build::native_platform_name(TargetPlatform)` | [136](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/build_specification/private/specification.cpp#L136) | — | — | — | `std::invalid_argument` |
| `dh::build::configuration_label(BuildConfiguration)` | [155](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/build_specification/private/specification.cpp#L155) | — | — | — | `std::invalid_argument` |
| `dh::build::resolve(BuildOperation, BuildOptions, HostTarget)` | [169](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/build_specification/private/specification.cpp#L169), [181](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/build_specification/private/specification.cpp#L181), [188](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/build_specification/private/specification.cpp#L188), [193](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/build_specification/private/specification.cpp#L193), [199](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/build_specification/private/specification.cpp#L199) | — | — | — | `std::invalid_argument` |

### src/cli/private/command_line.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/cli/private/command_line.cpp) · cli / CPP-12 · 6 throw, 3 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::cli::namespace_definition::workflow_name(WorkflowArgument, std::span<const std::string>, size_t)` | [219](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/cli/private/command_line.cpp#L219) | — | — | — | `std::invalid_argument` |
| `dh::cli::namespace_definition::read_option(Options, CommandSpec, std::span<const std::string>, size_t, std::set<Option>)` | [239](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/cli/private/command_line.cpp#L239), [244](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/cli/private/command_line.cpp#L244) | — | — | — | `std::invalid_argument` |
| `dh::cli::namespace_definition::options(std::span<const std::string>)` | [294](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/cli/private/command_line.cpp#L294) | — | — | — | `std::invalid_argument` |
| `dh::cli::namespace_definition::exit_code(Outcome)` | [334](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/cli/private/command_line.cpp#L334) | — | — | — | `std::logic_error` |
| `dh::cli::namespace_definition::dispatch(Options, Commands, std::ostream, std::ostream, void)` | [410](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/cli/private/command_line.cpp#L410) | — | — | — | `std::invalid_argument` |
| `dh::cli::command_line(std::span<const std::string>, application::Commands, std::ostream, std::ostream, void)` | — | [423](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/cli/private/command_line.cpp#L423), [438](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/cli/private/command_line.cpp#L438), [443](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/cli/private/command_line.cpp#L443) | [419](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/cli/private/command_line.cpp#L419) | — | `(const application::MachineRecoveryBlocked &blocked)`, `(const std::invalid_argument &invalid)`, `(const std::exception &failure)` |

### src/cli/private/render_environment.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/cli/private/render_environment.cpp) · cli / CPP-12 · 3 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::cli::dependency_scope_name(DependencyScope)` | [25](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/cli/private/render_environment.cpp#L25) | — | — | — | `std::logic_error` |
| `dh::cli::machine_outcome_name(provisioning::MachineInstallOutcome)` | [264](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/cli/private/render_environment.cpp#L264) | — | — | — | `std::logic_error` |
| `dh::cli::machine_recovery_name(provisioning::MachineRecoveryState)` | [282](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/cli/private/render_environment.cpp#L282) | — | — | — | `std::logic_error` |

### src/content_policy/private/evaluation.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/content_policy/private/evaluation.cpp) · content_policy / CPP-09 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::content::finding_kind_name(FindingKind)` | [19](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/content_policy/private/evaluation.cpp#L19) | — | — | — | `std::logic_error` |

### src/content_policy_contracts/private/policy_definition.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/content_policy_contracts/private/policy_definition.cpp) · content_policy_contracts / CPP-09 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::content::severity_name(Severity)` | [85](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/content_policy_contracts/private/policy_definition.cpp#L85) | — | — | — | `std::logic_error` |

### src/darkhephy/private/entry_posix.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/entry_posix.cpp) · darkhephy / CPP-12 · 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `main(int, char)` | — | [18](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/entry_posix.cpp#L18) | [7](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/entry_posix.cpp#L7) | — | `(const std::exception &error)` |

### src/darkhephy/private/entry_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/entry_windows.cpp) · darkhephy / CPP-12 · 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `wmain(int, wchar_t)` | — | [19](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/entry_windows.cpp#L19) | [8](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/entry_windows.cpp#L8) | — | `(const std::exception &error)` |

### src/darkhephy/private/production/commands.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/commands.cpp) · darkhephy / CPP-12 · 4 throw, 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::production::create_command_file(fs::path, std::string_view)` | [38](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/commands.cpp#L38) | — | — | — | `std::logic_error` |
| `dh::production::read_definition(fs::path)` | [53](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/commands.cpp#L53) | — | — | — | `std::runtime_error` |
| `dh::production::validate_engine_inputs(Definition, fs::path)` | [76](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/commands.cpp#L76) | [74](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/commands.cpp#L74) | [70](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/commands.cpp#L70) | — | `(const std::runtime_error &error)`, `std::invalid_argument` |
| `dh::production::CommandServices::inspect_project(Definition)` | [117](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/commands.cpp#L117) | — | — | — | `std::runtime_error` |

### src/darkhephy/private/production/environment_run.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/environment_run.cpp) · darkhephy / CPP-12 · 3 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::production::stop_if_cancelled()` | [17](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/environment_run.cpp#L17) | — | — | — | `std::runtime_error` |
| `dh::production::preparation_failure_name(provisioning::Failure)` | [49](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/environment_run.cpp#L49) | — | — | — | `std::logic_error` |
| `dh::production::write_environment_report(fs::path, EnvironmentPlan, EnvironmentRunReport, std::string_view)` | [122](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/environment_run.cpp#L122) | — | — | — | `std::runtime_error` |

### src/darkhephy/private/production/managed_setup.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/managed_setup.cpp) · darkhephy / CPP-12 · 5 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::production::require_machine_recovery_clear()` | [41](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/managed_setup.cpp#L41) | — | — | — | `application::MachineRecoveryBlocked` |
| `dh::production::inspect_source_handoff(WorkflowOptions, Definition, ResolvedPlan, UnrealEngineLifecycle)` | [53](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/managed_setup.cpp#L53), [58](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/managed_setup.cpp#L58) | — | — | — | `std::runtime_error` |
| `dh::production::run_machine_setup::(const provisioning::MachineInstall &install)::(provisioning::MachineComponent component, std::optional<environment::Version> exact) (lambda at 124)` | [133](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/managed_setup.cpp#L133) | — | — | — | `std::runtime_error` |
| `dh::production::run_machine_setup(WorkflowOptions, Definition, ResolvedPlan, OperatorProfile, UnrealEngineLifecycle)` | [162](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/managed_setup.cpp#L162) | — | — | — | `application::MachineRecoveryBlocked` |

### src/darkhephy/private/production/publication_run.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/publication_run.hpp) · darkhephy / CPP-12 · 7 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::production::publication_directory(fs::path, std::string, std::string_view, Destinations, PublicationPaths, std::function<void(const fs::path &)>)` | [28](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/publication_run.hpp#L28), [36](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/publication_run.hpp#L36), [44](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/publication_run.hpp#L44) | — | — | — | `std::invalid_argument`, `std::runtime_error` |
| `dh::production::engine_result_failed(execution::EngineResult, Operation, application::RunReports)` | [103](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/publication_run.hpp#L103), [110](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/publication_run.hpp#L110) | — | — | — | `std::invalid_argument`, `std::runtime_error` |
| `dh::production::verify_collected_product(execution::EngineResult, std::optional<artifacts::VerifiedProduct>)` | [129](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/publication_run.hpp#L129) | — | — | — | `std::logic_error` |
| `dh::production::workflow_outcome(execution::Result)` | [142](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/publication_run.hpp#L142) | — | — | — | `std::runtime_error` |

### src/darkhephy/private/production/ugs_run_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/ugs_run_windows.cpp) · darkhephy / CPP-12 · 4 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::production::run_ugs_application(WorkflowOptions, ResolvedPlan)` | [24](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/ugs_run_windows.cpp#L24), [32](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/ugs_run_windows.cpp#L32), [46](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/ugs_run_windows.cpp#L46), [54](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/ugs_run_windows.cpp#L54) | — | — | — | `std::invalid_argument`, `std::runtime_error` |

### src/darkhephy/private/production/unreal_observation.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/unreal_observation.cpp) · darkhephy / CPP-12 · 4 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::production::require_engine_root(WorkflowOptions)` | [35](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/unreal_observation.cpp#L35) | — | — | — | `std::runtime_error` |
| `dh::production::locate_unreal(WorkflowOptions, dh::EngineResource, dh::HostTarget, std::span<const dh::ResolvedStep>)` | [132](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/unreal_observation.cpp#L132), [142](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/unreal_observation.cpp#L142) | — | — | — | `std::runtime_error` |
| `dh::production::revalidate_capabilities(ResolvedPlan, EngineAdapter)` | [275](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/unreal_observation.cpp#L275) | — | — | — | `std::runtime_error` |

### src/darkhephy/private/production/workflow_observations.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_observations.cpp) · darkhephy / CPP-12 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::production::namespace_definition::UnrealWorkflowObservations::require_unambiguous_legacy_target(WorkflowEnvironment)` | [95](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_observations.cpp#L95) | — | — | — | `std::invalid_argument` |

### src/darkhephy/private/production/workflow_run.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run.cpp) · darkhephy / CPP-12 · 7 throw, 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::production::WorkflowRun::locate_engine()` | [48](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run.cpp#L48) | — | — | — | `std::runtime_error` |
| `dh::production::WorkflowRun::select_output()` | [64](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run.cpp#L64), [77](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run.cpp#L77) | — | — | — | `std::invalid_argument` |
| `dh::production::WorkflowRun::validate_directory_store(fs::path, fs::path)` | [100](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run.cpp#L100) | — | — | — | `std::invalid_argument` |
| `dh::production::WorkflowRun::prepare_output()` | [126](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run.cpp#L126) | — | — | — | `std::runtime_error` |
| `dh::production::WorkflowRun::qualify_step(ResolvedStep)` | [142](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run.cpp#L142) | — | — | — | `std::runtime_error` |
| `dh::production::WorkflowRun::verify(EnvironmentPlan)` | [235](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run.cpp#L235) | [232](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run.cpp#L232) | [194](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run.cpp#L194) | — | `(const std::exception &error)`, `rethrow` |

### src/darkhephy/private/production/workflow_run_editor_posix.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run_editor_posix.cpp) · darkhephy / CPP-12 · 3 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::production::WorkflowRun::publish_editor_archive(ArchiveBinding, size_t)` | [11](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run_editor_posix.cpp#L11) | — | — | — | `std::logic_error` |
| `dh::production::WorkflowRun::perform_editor(execution::Step)` | [16](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run_editor_posix.cpp#L16) | — | — | — | `std::logic_error` |
| `dh::production::run_ugs_application(WorkflowOptions, ResolvedPlan)` | [30](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run_editor_posix.cpp#L30) | — | — | — | `std::runtime_error` |

### src/darkhephy/private/production/workflow_run_editor_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run_editor_windows.cpp) · darkhephy / CPP-12 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::production::WorkflowRun::prepare_editor_resume()` | [91](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run_editor_windows.cpp#L91) | — | — | — | `std::invalid_argument` |

### src/darkhephy/private/production/workflow_run_publication.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run_publication.cpp) · darkhephy / CPP-12 · 10 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::production::WorkflowRun::validate_publication(ResolvedStep, size_t)` | [35](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run_publication.cpp#L35), [47](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run_publication.cpp#L47) | — | — | — | `std::logic_error`, `std::invalid_argument` |
| `dh::production::WorkflowRun::validate_directory_publication(PublishEffect, size_t)` | [75](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run_publication.cpp#L75), [81](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run_publication.cpp#L81) | — | — | — | `std::invalid_argument` |
| `dh::production::WorkflowRun::publish_http(PublishEffect, OperatorProfile, size_t, artifacts::VerifiedProduct, artifacts::ZipExport)` | [107](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run_publication.cpp#L107) | — | — | — | `std::invalid_argument` |
| `dh::production::WorkflowRun::publish_http::(const auto &use) (lambda at 113)` | [118](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run_publication.cpp#L118) | — | — | — | `std::invalid_argument` |
| `dh::production::WorkflowRun::perform_publish(execution::Step)` | [150](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run_publication.cpp#L150), [158](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run_publication.cpp#L158) | — | — | — | `std::runtime_error`, `std::logic_error` |
| `dh::production::WorkflowRun::perform_publish (lambda at 176)` | [188](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run_publication.cpp#L188), [206](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/production/workflow_run_publication.cpp#L206) | — | — | — | `std::invalid_argument` |

### src/darkhephy/private/startup.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/startup.cpp) · darkhephy / CPP-12 · 2 catch, 2 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `namespace_definition::project_source(dh::source_control::ProjectQuery)` | — | [40](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/startup.cpp#L40), [72](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/startup.cpp#L72) | [25](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/startup.cpp#L25), [56](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/darkhephy/private/startup.cpp#L56) | — | `(const fs::filesystem_error &)`, `(const std::runtime_error &)` |

### src/directory/private/provider_posix.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_posix.cpp) · directory / CPP-11 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::DirectoryProvider::commit(PublicationRequest, VerifiedProduct, std::function<void()>)` | [14](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_posix.cpp#L14) | — | — | — | `std::runtime_error` |

### src/directory/private/provider_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp) · directory / CPP-11 · 15 throw, 5 catch, 5 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::namespace_definition::ArchiveScratch::ArchiveScratch(fs::path)` | [53](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L53) | — | — | — | `std::runtime_error` |
| `dh::artifacts::namespace_definition::ArchiveScratch::~ArchiveScratch()` | — | [64](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L64) | [60](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L60) | — | `(const std::exception &)` |
| `dh::artifacts::namespace_definition::verify_receipt(fs::path, std::string, FileInventory, std::function<void()>)` | [86](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L86), [94](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L94) | — | — | — | `std::runtime_error` |
| `dh::artifacts::namespace_definition::stage_tree(fs::path, fs::path, FileInventory, std::string, std::function<void()>)` | [135](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L135) | [124](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L124), [131](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L131) | [106](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L106), [127](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L127) | — | `(...)`, `(const std::exception &)`, `rethrow` |
| `dh::artifacts::namespace_definition::hold_archive_source(std::optional<File>, ZipExport, bool, bool)` | [148](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L148) | — | — | — | `std::runtime_error` |
| `dh::artifacts::namespace_definition::stage_archive(ArchiveScratch, fs::path, File, ZipExport, fs::path, ArchiveDropReceipt, bool, std::string_view, std::function<void()>)` | [168](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L168), [187](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L187) | [183](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L183) | [179](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L179) | — | `std::runtime_error`, `(const fs::filesystem_error &)`, `rethrow` |
| `dh::artifacts::namespace_definition::validate_archive(ZipExport, Manifest)` | [198](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L198) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::namespace_definition::publication_filename(ZipExport, fs::path, fs::path, std::string_view)` | [208](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L208), [217](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L217) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::DirectoryProvider::commit::(const std::string &committed_key, const std::string &expected_receipt) -> std::optional<PublicationLocation> (lambda at 276)` | [287](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L287) | — | — | — | `std::runtime_error` |
| `dh::artifacts::DirectoryProvider::commit(PublicationRequest, VerifiedProduct, std::function<void()>)` | [313](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L313), [327](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L327) | [323](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L323) | [319](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L319) | — | `std::runtime_error`, `(const fs::filesystem_error &)`, `rethrow` |
| `dh::artifacts::DirectoryProvider::commit_archive(PublicationRequest, VerifiedProduct, std::function<void()>)` | [371](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L371), [392](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/provider_windows.cpp#L392) | — | — | — | `std::invalid_argument`, `std::runtime_error` |

### src/directory/private/store_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/store_windows.cpp) · directory / CPP-11 · 10 throw, 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::directory_detail::remove_orphan(fs::path)` | [26](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/store_windows.cpp#L26) | — | — | — | `std::runtime_error` |
| `dh::artifacts::directory_detail::recover_staging(fs::path)` | [44](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/store_windows.cpp#L44), [54](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/store_windows.cpp#L54), [70](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/store_windows.cpp#L70) | — | — | — | `std::runtime_error` |
| `dh::artifacts::directory_detail::probe_rename(fs::path)` | [93](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/store_windows.cpp#L93), [106](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/store_windows.cpp#L106) | — | — | — | `std::runtime_error` |
| `dh::artifacts::directory_detail::rename_replace(fs::path, fs::path)` | [117](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/store_windows.cpp#L117) | — | — | — | `fs::filesystem_error` |
| `dh::artifacts::directory_detail::probe_replace(fs::path)` | [130](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/store_windows.cpp#L130) | — | — | — | `std::runtime_error` |
| `dh::artifacts::directory_detail::read_latest(fs::path)` | [157](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/store_windows.cpp#L157) | — | — | — | `std::runtime_error` |
| `dh::artifacts::directory_detail::advance_latest(fs::path, fs::path, std::string)` | [181](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/store_windows.cpp#L181) | [176](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/store_windows.cpp#L176) | [172](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/directory/private/store_windows.cpp#L172) | — | `(const fs::filesystem_error &)`, `rethrow` |

### src/engine_contracts/public/binding.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/engine_contracts/public/binding.hpp) · engine_contracts / CPP-11 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::require_content_policy_scenes(ResolvedContentPolicy, bool)` | [67](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/engine_contracts/public/binding.hpp#L67) | — | — | — | `std::invalid_argument` |

### src/environment/private/dependency_inspection.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/environment/private/dependency_inspection.cpp) · environment / CPP-10 · 1 throw, 2 catch, 2 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::observe_custom_installation(std::filesystem::path, environment::RequirementKind)` | — | [110](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/environment/private/dependency_inspection.cpp#L110) | [60](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/environment/private/dependency_inspection.cpp#L60) | — | `(const fs::filesystem_error &error)` |
| `dh::environment::inspect_readiness(std::vector<Recipe>, std::string_view, std::filesystem::path, bool, ResolveEngineRecipe, ObserveEngineRequirement)` | [144](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/environment/private/dependency_inspection.cpp#L144) | [140](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/environment/private/dependency_inspection.cpp#L140) | [134](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/environment/private/dependency_inspection.cpp#L134) | — | `(const std::exception &error)`, `rethrow` |

### src/environment_contracts/private/recipe_resolution.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/environment_contracts/private/recipe_resolution.cpp) · environment_contracts / CPP-10 · 6 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::environment::kind_name(RequirementKind)` | [93](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/environment_contracts/private/recipe_resolution.cpp#L93) | — | — | — | `std::logic_error` |
| `dh::environment::state_name(InspectionState)` | [137](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/environment_contracts/private/recipe_resolution.cpp#L137) | — | — | — | `std::logic_error` |
| `dh::environment::VersionConstraint::VersionConstraint(std::optional<Version>, std::optional<Version>)` | [145](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/environment_contracts/private/recipe_resolution.cpp#L145) | — | — | — | `std::invalid_argument` |
| `dh::environment::&require_resolved(const Resolution &resolution)` | [346](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/environment_contracts/private/recipe_resolution.cpp#L346), [369](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/environment_contracts/private/recipe_resolution.cpp#L369), [372](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/environment_contracts/private/recipe_resolution.cpp#L372) | — | — | — | `std::invalid_argument`, `std::logic_error` |

### src/execution/private/step_execution.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/execution/private/step_execution.cpp) · execution / CPP-12 · 5 throw, 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::execution::namespace_definition::requires_verification(ResolvedPlan, std::function<void(const EnvironmentPlan &)>)` | [26](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/execution/private/step_execution.cpp#L26), [35](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/execution/private/step_execution.cpp#L35) | — | — | — | `std::invalid_argument` |
| `dh::execution::namespace_definition::verify_producer(ResolvedStep, Result)` | [90](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/execution/private/step_execution.cpp#L90) | — | — | — | `std::logic_error` |
| `dh::execution::namespace_definition::perform_step(Step, Effects, Result)` | [212](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/execution/private/step_execution.cpp#L212) | — | — | — | `std::logic_error` |
| `dh::execution::&Step::run_engine(const engine::ProbeResult &observed, const std::filesystem::path &project, const std::filesystem::path &output, const engine::LowerPort &lower, const engine::CollectPort &collect, const RunWork &run)` | [241](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/execution/private/step_execution.cpp#L241) | — | — | — | `std::logic_error` |
| `dh::execution::execute(ResolvedPlan, Effects)` | — | [283](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/execution/private/step_execution.cpp#L283) | [279](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/execution/private/step_execution.cpp#L279) | — | `(...)` |

### src/git/private/workspace.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/git/private/workspace.cpp) · git / CPP-10 · 11 throw, 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::source_control::namespace_definition::ObservationDirectory::ObservationDirectory(fs::path)` | [30](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/git/private/workspace.cpp#L30), [38](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/git/private/workspace.cpp#L38) | — | — | — | `std::runtime_error` |
| `dh::source_control::namespace_definition::checked_output(fs::path, platform::ProcessContext, fs::path, std::span<const std::string>)` | [59](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/git/private/workspace.cpp#L59) | — | — | — | `std::runtime_error` |
| `dh::source_control::namespace_definition::write_scratch(fs::path, std::string_view)` | [77](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/git/private/workspace.cpp#L77) | — | — | — | `std::runtime_error` |
| `dh::source_control::namespace_definition::records(std::string_view)` | [89](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/git/private/workspace.cpp#L89) | — | — | — | `std::runtime_error` |
| `dh::source_control::namespace_definition::configured_ignore_file(fs::path, std::string_view, size_t)` | [143](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/git/private/workspace.cpp#L143) | — | — | — | `std::runtime_error` |
| `dh::source_control::namespace_definition::configure_observation(fs::path, fs::path, fs::path, fs::path, platform::ProcessContext, std::vector<std::string>)` | [171](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/git/private/workspace.cpp#L171), [189](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/git/private/workspace.cpp#L189) | — | — | — | `std::runtime_error` |
| `dh::source_control::namespace_definition::verify_attributes (lambda at 216)` | [225](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/git/private/workspace.cpp#L225), [232](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/git/private/workspace.cpp#L232) | — | — | — | `std::runtime_error` |
| `dh::source_control::namespace_definition::verify_attributes(fs::path, fs::path, platform::ProcessContext, std::vector<std::string>, std::set<std::string>, std::vector<std::string_view>)` | [245](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/git/private/workspace.cpp#L245) | — | — | — | `std::runtime_error` |
| `dh::source_control::inspect_git_workspace(fs::path, fs::path)` | — | [459](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/git/private/workspace.cpp#L459) | [435](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/git/private/workspace.cpp#L435) | — | `(const std::runtime_error &)` |

### src/http/private/provider_posix.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/provider_posix.cpp) · http / CPP-11 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::HttpProvider::commit(PublicationRequest, VerifiedProduct, std::function<void()>)` | [14](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/provider_posix.cpp#L14) | — | — | — | `std::runtime_error` |

### src/http/private/provider_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/provider_windows.cpp) · http / CPP-11 · 11 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::namespace_definition::validate_http_settings(HttpPublication, bool, bool, bool)` | [38](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/provider_windows.cpp#L38), [45](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/provider_windows.cpp#L45) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::namespace_definition::replay_confirmation (lambda at 61)` | [64](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/provider_windows.cpp#L64) | — | — | — | `std::runtime_error` |
| `dh::artifacts::namespace_definition::replay_confirmation(ReceiptPaths, std::string, ZipExport, std::function<void()>)` | [88](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/provider_windows.cpp#L88) | — | — | — | `std::runtime_error` |
| `dh::artifacts::namespace_definition::has_pending_transfer(fs::path, bool)` | [101](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/provider_windows.cpp#L101) | — | — | — | `std::runtime_error` |
| `dh::artifacts::namespace_definition::deliver(HttpPublication, File, FileEvidence, std::optional<ContentQualification>, HttpWireBody, std::string, std::wstring_view, std::function<void()>, std::function<void()>, ReceiptPaths, std::string)` | [132](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/provider_windows.cpp#L132), [135](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/provider_windows.cpp#L135), [139](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/provider_windows.cpp#L139) | — | — | — | `std::runtime_error` |
| `dh::artifacts::HttpProvider::commit(PublicationRequest, VerifiedProduct, std::function<void()>)` | [154](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/provider_windows.cpp#L154), [163](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/provider_windows.cpp#L163), [181](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/provider_windows.cpp#L181) | — | — | — | `std::invalid_argument`, `std::runtime_error` |

### src/http/private/transfer_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/transfer_windows.cpp) · http / CPP-11 · 11 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::artifacts::http_detail::HttpHandle::HttpHandle(HINTERNET)` | [32](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/transfer_windows.cpp#L32) | — | — | — | `std::runtime_error` |
| `dh::artifacts::http_detail::add_header(HttpHandle, std::wstring)` | [76](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/transfer_windows.cpp#L76) | — | — | — | `std::runtime_error` |
| `dh::artifacts::http_detail::parse_url(std::string_view)` | [188](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/transfer_windows.cpp#L188) | — | — | — | `std::invalid_argument` |
| `dh::artifacts::http_detail::configure_timeouts(HttpHandle)` | [202](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/transfer_windows.cpp#L202) | — | — | — | `std::runtime_error` |
| `dh::artifacts::http_detail::configure_safeguards(HttpHandle)` | [212](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/transfer_windows.cpp#L212) | — | — | — | `std::runtime_error` |
| `dh::artifacts::http_detail::add_bearer(HttpHandle, std::wstring_view)` | [255](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/transfer_windows.cpp#L255), [266](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/transfer_windows.cpp#L266) | — | — | — | `std::runtime_error` |
| `dh::artifacts::http_detail::send_archive_bytes(File, FileEvidence, bool, std::span<unsigned char>, FileHash, std::function<void()>, std::function<bool(std::string_view)>)` | [283](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/transfer_windows.cpp#L283), [299](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/transfer_windows.cpp#L299) | — | — | — | `std::runtime_error` |
| `dh::artifacts::http_detail::send_http (lambda at 361)` | [369](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/transfer_windows.cpp#L369) | — | — | — | `std::runtime_error` |
| `dh::artifacts::http_detail::send_http(HttpPublication, File, FileEvidence, std::optional<ContentQualification>, HttpWireBody, std::string, std::wstring_view, std::function<void()>, std::function<void()>)` | [387](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/http/private/transfer_windows.cpp#L387) | — | — | — | `std::runtime_error` |

### src/language/private/definition_binding.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/definition_binding.cpp) · language / CPP-09 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::parse(std::string_view, std::filesystem::path, Inputs)` | [49](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/definition_binding.cpp#L49) | — | — | — | `std::invalid_argument` |

### src/language/private/entry_binding.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/entry_binding.cpp) · language / CPP-09 · 2 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::language::EntryProjection::receive(EntryEvent)` | [70](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/entry_binding.cpp#L70) | — | — | — | `std::logic_error` |
| `dh::language::EntryProjection::error(EntryEvent, std::string_view, std::optional<SourceLocation>)` | [83](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/entry_binding.cpp#L83) | — | — | — | `std::invalid_argument` |

### src/language/private/entry_resources.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/entry_resources.cpp) · language / CPP-09 · 3 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::language::EntryProjection::http_field(EntryEvent, HttpStore)` | [152](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/entry_resources.cpp#L152) | — | — | — | `std::logic_error` |
| `dh::language::namespace_definition::policy_kind(content::PolicyField)` | [352](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/entry_resources.cpp#L352) | — | — | — | `std::logic_error` |
| `dh::language::EntryProjection::policy_field(EntryEvent, content::Policy)` | [440](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/entry_resources.cpp#L440) | — | — | — | `std::logic_error` |

### src/language/private/entry_steps.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/entry_steps.cpp) · language / CPP-09 · 2 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::language::EntryProjection::step_value(EntryEvent, Step)` | [112](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/entry_steps.cpp#L112) | — | — | — | `std::logic_error` |
| `dh::language::EntryProjection::package_option(EntryEvent, PackageOptions)` | [217](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/entry_steps.cpp#L217) | — | — | — | `std::logic_error` |

### src/language/private/inputs.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/inputs.cpp) · language / CPP-09 · 4 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::language::namespace_definition::external_input(Definition, ValueType, std::string_view)` | [43](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/inputs.cpp#L43) | — | — | — | `std::logic_error` |
| `dh::language::apply_inputs(Definition, Inputs)` | [108](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/inputs.cpp#L108) | — | — | — | `std::invalid_argument` |
| `dh::add_input(decltype(Inputs::explicit_values), std::string_view)` | [131](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/inputs.cpp#L131), [136](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/inputs.cpp#L136) | — | — | — | `std::invalid_argument` |

### src/language/private/interpolation.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/interpolation.cpp) · language / CPP-09 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::language::append_scalar(std::string, VariableValue)` | [30](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/interpolation.cpp#L30) | — | — | — | `std::logic_error` |

### src/language/private/modules.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/modules.cpp) · language / CPP-09 · 7 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::language::variable_issue(std::string_view, SourceLocation, std::string_view)` | [21](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/modules.cpp#L21) | — | — | — | `std::invalid_argument` |
| `dh::language::namespace_definition::read_module(std::filesystem::path, ModuleImport, PendingModule)` | [99](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/modules.cpp#L99), [107](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/modules.cpp#L107) | — | — | — | `std::invalid_argument` |
| `dh::language::bind_modules(Definition, Imports, std::filesystem::path)` | [125](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/modules.cpp#L125), [132](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/modules.cpp#L132), [162](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/modules.cpp#L162), [168](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/modules.cpp#L168) | — | — | — | `std::invalid_argument` |

### src/language/private/scope.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/scope.cpp) · language / CPP-09 · 3 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::language::namespace_definition::&external_value(const VariableReference &reference, const BoundImports &imports, const VariableScope *globals)` | [21](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/scope.cpp#L21), [35](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/scope.cpp#L35), [45](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/scope.cpp#L45) | — | — | — | `std::invalid_argument` |

### src/language/private/types.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/types.cpp) · language / CPP-09 · 2 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::language::namespace_definition::initializer_error(std::string_view, std::string_view, SourceLocation)` | [138](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/types.cpp#L138) | — | — | — | `std::invalid_argument` |
| `dh::language::binding_error(VariableSource, std::string_view)` | [235](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/language/private/types.cpp#L235) | — | — | — | `std::invalid_argument` |

### src/models/public/json_fields.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/models/public/json_fields.hpp) · models / CPP-09 · 3 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::json::detail::JsonReader::invalid()` | [32](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/models/public/json_fields.hpp#L32) | — | — | — | `std::runtime_error` |
| `dh::json::unsigned_field(Fields, std::string_view, char)` | [307](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/models/public/json_fields.hpp#L307) | — | — | — | `std::invalid_argument` |
| `dh::json::require_string_field(Fields, std::string_view, std::string_view)` | [319](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/models/public/json_fields.hpp#L319) | — | — | — | `std::runtime_error` |

### src/models/public/legacy/host_target.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/models/public/legacy/host_target.hpp) · models / CPP-09 · 1 noexcept

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `current_host_target (declaration)` | — | — | — | [6](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/models/public/legacy/host_target.hpp#L6) | — |

### src/models/public/operation.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/models/public/operation.hpp) · models / CPP-09 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::operation_name(Operation)` | [50](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/models/public/operation.hpp#L50) | — | — | — | `std::logic_error` |

### src/perforce/private/archive_publication.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/archive_publication.cpp) · perforce / CPP-10 · 2 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::source_control::validate_archive_publication_grant(std::string_view, fs::path)` | [17](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/archive_publication.cpp#L17), [25](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/archive_publication.cpp#L25) | — | — | — | `std::invalid_argument` |

### src/perforce/private/archive_publication_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/archive_publication_windows.cpp) · perforce / CPP-10 · 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::source_control::publish_archive(std::string_view, artifacts::ZipExport, artifacts::ArchiveVersion, fs::path, std::function<void()>)` | — | [353](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/archive_publication_windows.cpp#L353) | [349](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/archive_publication_windows.cpp#L349) | — | `(const std::runtime_error &)` |

### src/perforce/private/client_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/client_windows.cpp) · perforce / CPP-10 · 1 throw, 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::source_control::detail::fail(char)` | [11](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/client_windows.cpp#L11) | — | — | — | `EvidenceError` |
| `dh::source_control::detail::parse_response(std::string_view, std::span<const std::string_view>, bool)` | — | [149](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/client_windows.cpp#L149) | [145](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/client_windows.cpp#L145) | — | `(const std::runtime_error &)` |

### src/perforce/private/engine_import_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/engine_import_windows.cpp) · perforce / CPP-10 · 2 throw, 4 catch, 2 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::source_control::inspect_perforce_engine(fs::path, GitRevisionView)` | [290](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/engine_import_windows.cpp#L290) | [288](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/engine_import_windows.cpp#L288), [292](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/engine_import_windows.cpp#L292) | [259](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/engine_import_windows.cpp#L259) | — | `(const EvidenceError &)`, `rethrow`, `(const std::exception &)` |
| `dh::source_control::inspect_ugs_source(fs::path, fs::path, GitRevisionView)` | [360](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/engine_import_windows.cpp#L360) | [358](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/engine_import_windows.cpp#L358), [362](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/engine_import_windows.cpp#L362) | [303](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/engine_import_windows.cpp#L303) | — | `(const EvidenceError &)`, `rethrow`, `(const std::exception &)` |

### src/perforce/private/provider_detail.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/provider_detail.hpp) · perforce / CPP-10 · 2 throw, 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::source_control::detail::Client::read(std::vector<std::string>, std::initializer_list<std::string_view>, bool, size_t)` | [182](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/provider_detail.hpp#L182) | [172](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/provider_detail.hpp#L172) | [163](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/provider_detail.hpp#L163) | — | `(const std::runtime_error &)`, `EvidenceError` |
| `dh::source_control::detail::Client::write(std::vector<std::string>, unsigned, fs::path)` | [204](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/provider_detail.hpp#L204) | — | — | — | `EvidenceError` |

### src/perforce/private/provider_posix.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/provider_posix.cpp) · perforce / CPP-10 · 4 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::source_control::inspect_perforce_engine(std::filesystem::path, GitRevisionView)` | [12](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/provider_posix.cpp#L12) | — | — | — | `std::runtime_error` |
| `dh::source_control::inspect_ugs_source(std::filesystem::path, std::filesystem::path, GitRevisionView)` | [17](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/provider_posix.cpp#L17) | — | — | — | `std::runtime_error` |
| `dh::source_control::materialize_ugs_application(std::filesystem::path, GitRevisionView, std::filesystem::path, std::function<void()>)` | [23](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/provider_posix.cpp#L23) | — | — | — | `std::runtime_error` |
| `dh::source_control::publish_archive(std::string_view, artifacts::ZipExport, artifacts::ArchiveVersion, std::filesystem::path, std::function<void()>)` | [29](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/provider_posix.cpp#L29) | — | — | — | `std::runtime_error` |

### src/perforce/private/snapshot.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/snapshot.cpp) · perforce / CPP-10 · 2 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::source_control::perforce_selected(fs::path, bool, bool)` | [13](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/snapshot.cpp#L13), [19](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/snapshot.cpp#L19) | — | — | — | `std::runtime_error` |

### src/perforce/private/snapshot_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/snapshot_windows.cpp) · perforce / CPP-10 · 3 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::source_control::inspect_perforce_project(fs::path)` | — | [251](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/snapshot_windows.cpp#L251), [255](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/snapshot_windows.cpp#L255), [259](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/snapshot_windows.cpp#L259) | [203](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/perforce/private/snapshot_windows.cpp#L203) | — | `(const fs::filesystem_error &)`, `(const EvidenceError &error)`, `(const std::exception &)` |

### src/platform_contracts/public/bounded_metadata.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/bounded_metadata.hpp) · platform_contracts / CPP-10 · 2 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::platform::read_metadata(std::filesystem::path)` | [15](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/bounded_metadata.hpp#L15), [23](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/bounded_metadata.hpp#L23) | — | — | — | `std::runtime_error` |

### src/platform_contracts/public/effects.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/effects.hpp) · platform_contracts / CPP-10 · 1 noexcept

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `cancellation_requested (declaration)` | — | — | — | [16](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/effects.hpp#L16) | — |

### src/platform_contracts/public/network_logon.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/network_logon.hpp) · platform_contracts / CPP-10 · 1 noexcept

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `clear_credential (declaration)` | — | — | — | [17](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/network_logon.hpp#L17) | — |

### src/platform_contracts/public/windows_files.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp) · platform_contracts / CPP-10 · 15 throw, 2 catch, 2 try, 2 noexcept

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::platform::windows_files::windows_error(char, fs::path, DWORD)` | [34](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L34) | — | — | — | `fs::filesystem_error` |
| `dh::platform::windows_files::DirectoryPins::DirectoryPins(fs::path, void, bool)` | [62](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L62) | [59](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L59) | [44](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L44) | — | `(...)`, `rethrow` |
| `dh::platform::windows_files::DirectoryPins::pin(fs::path)` | [90](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L90), [100](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L100) | [97](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L97) | [93](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L93) | — | `std::invalid_argument`, `(...)`, `rethrow` |
| `close (declaration)` | — | — | — | [105](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L105) | — |
| `dh::platform::windows_files::File::File(fs::path, DWORD, DWORD, DWORD)` | [134](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L134) | — | — | — | `std::invalid_argument` |
| `discard_open_file (declaration)` | — | — | — | [181](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L181) | — |
| `dh::platform::windows_files::write_bytes(File, void, DWORD, fs::path)` | [220](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L220) | — | — | — | `std::runtime_error` |
| `dh::platform::windows_files::try_lock(File)` | [254](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L254) | — | — | — | `std::system_error` |
| `dh::platform::windows_files::require_exclusion(fs::path)` | [268](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L268) | — | — | — | `std::runtime_error` |
| `dh::platform::windows_files::StoreLock::StoreLock(fs::path, std::function<void()>)` | [288](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L288) | — | — | — | `std::runtime_error` |
| `dh::platform::windows_files::rename_exclusive(fs::path, fs::path)` | [306](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L306) | — | — | — | `fs::filesystem_error` |
| `dh::platform::windows_files::Sha256::Sha256()` | [317](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L317), [323](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L323) | — | — | — | `std::runtime_error` |
| `dh::platform::windows_files::Sha256::add(std::span<const unsigned char>)` | [341](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L341) | — | — | — | `std::runtime_error` |
| `dh::platform::windows_files::Sha256::finish()` | [350](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L350) | — | — | — | `std::runtime_error` |
| `dh::platform::windows_files::read_document(fs::path, size_t)` | [375](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_contracts/public/windows_files.hpp#L375) | — | — | — | `std::runtime_error` |

### src/platform_services/private/effects_posix.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_posix.cpp) · platform_services / CPP-10 · 4 throw, 2 noexcept

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `current_host_target (declaration)` | — | — | — | [16](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_posix.cpp#L16) | — |
| `dh::platform::watch_cancellation()` | [45](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_posix.cpp#L45), [51](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_posix.cpp#L51) | — | — | — | `std::runtime_error` |
| `cancellation_requested (declaration)` | — | — | — | [55](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_posix.cpp#L55) | — |
| `dh::platform::inspect_path(fs::path)` | [189](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_posix.cpp#L189) | — | — | — | `std::invalid_argument` |
| `dh::platform::with_session_lock(std::wstring_view, std::function<void()>, std::function<void()>, std::string_view, std::string_view)` | [205](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_posix.cpp#L205) | — | — | — | `std::runtime_error` |

### src/platform_services/private/effects_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_windows.cpp) · platform_services / CPP-10 · 8 throw, 2 noexcept

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `current_host_target (declaration)` | — | — | — | [19](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_windows.cpp#L19) | — |
| `dh::platform::watch_cancellation()` | [49](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_windows.cpp#L49) | — | — | — | `std::runtime_error` |
| `cancellation_requested (declaration)` | — | — | — | [53](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_windows.cpp#L53) | — |
| `dh::platform::environment_value(std::string_view)` | [76](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_windows.cpp#L76) | — | — | — | `std::runtime_error` |
| `dh::platform::binary_stdout()` | [203](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_windows.cpp#L203) | — | — | — | `std::runtime_error` |
| `dh::platform::inspect_path(fs::path)` | [231](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_windows.cpp#L231), [237](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_windows.cpp#L237) | — | — | — | `fs::filesystem_error`, `std::invalid_argument` |
| `dh::platform::with_session_lock(std::wstring_view, std::function<void()>, std::function<void()>, std::string_view, std::string_view)` | [262](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_windows.cpp#L262), [274](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_windows.cpp#L274) | — | — | — | `std::runtime_error` |
| `dh::platform::system_command_interpreter()` | [286](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/effects_windows.cpp#L286) | — | — | — | `std::runtime_error` |

### src/platform_services/private/files_and_argument_quoting.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/files_and_argument_quoting.cpp) · platform_services / CPP-10 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::platform::read_file(std::filesystem::path, std::string_view)` | [25](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/files_and_argument_quoting.cpp#L25) | — | — | — | `std::runtime_error` |

### src/platform_services/private/network_logon_posix.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/network_logon_posix.cpp) · platform_services / CPP-10 · 1 throw, 1 noexcept

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::platform::start_network_logon(std::span<const wchar_t>)` | [8](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/network_logon_posix.cpp#L8) | — | — | — | `std::invalid_argument` |
| `clear_credential (declaration)` | — | — | — | [16](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/network_logon_posix.cpp#L16) | — |

### src/platform_services/private/network_logon_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/network_logon_windows.cpp) · platform_services / CPP-10 · 3 throw, 1 noexcept

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::platform::namespace_definition::SmbLogon::SmbLogon (lambda at 15)` | [19](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/network_logon_windows.cpp#L19) | — | — | — | `std::runtime_error` |
| `dh::platform::namespace_definition::SmbLogon::SmbLogon(std::span<const wchar_t>)` | [34](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/network_logon_windows.cpp#L34), [40](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/network_logon_windows.cpp#L40) | — | — | — | `std::runtime_error` |
| `clear_credential (declaration)` | — | — | — | [73](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/network_logon_windows.cpp#L73) | — |

### src/platform_services/private/observation_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/observation_windows.cpp) · platform_services / CPP-10 · 4 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::platform::registry_string(RegistryHive, std::wstring, wchar_t, RegistryString, std::string_view)` | [43](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/observation_windows.cpp#L43), [49](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/observation_windows.cpp#L49) | — | — | — | `std::runtime_error` |
| `dh::platform::registry_subkeys(RegistryHive, std::wstring, std::string_view)` | [68](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/observation_windows.cpp#L68), [87](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/observation_windows.cpp#L87) | — | — | — | `std::runtime_error` |

### src/platform_services/private/process_posix.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_posix.cpp) · platform_services / CPP-10 · 10 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::platform::namespace_definition::SpawnActions::SpawnActions()` | [26](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_posix.cpp#L26) | — | — | — | `std::runtime_error` |
| `dh::platform::namespace_definition::SpawnGroup::SpawnGroup()` | [48](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_posix.cpp#L48) | — | — | — | `std::runtime_error` |
| `dh::platform::namespace_definition::Child::poll()` | [107](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_posix.cpp#L107) | — | — | — | `std::runtime_error` |
| `dh::platform::namespace_definition::configure_actions(SpawnActions, ProcessRequest)` | [185](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_posix.cpp#L185), [199](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_posix.cpp#L199) | — | — | — | `std::runtime_error` |
| `dh::platform::namespace_definition::wait_for_exit(Child, ProcessRequest)` | [213](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_posix.cpp#L213) | — | — | — | `std::runtime_error` |
| `dh::platform::run_process(ProcessRequest)` | [235](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_posix.cpp#L235), [241](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_posix.cpp#L241), [255](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_posix.cpp#L255), [262](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_posix.cpp#L262) | — | — | — | `std::runtime_error`, `std::logic_error` |

### src/platform_services/private/process_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_windows.cpp) · platform_services / CPP-10 · 14 throw, 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::platform::namespace_definition::child_environment(ProcessContext)` | [28](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_windows.cpp#L28) | — | — | — | `std::runtime_error` |
| `dh::platform::namespace_definition::StartupAttributes::initialize(DWORD)` | [107](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_windows.cpp#L107) | — | — | — | `std::runtime_error` |
| `dh::platform::namespace_definition::StartupAttributes::set(DWORD_PTR, void, size_t)` | [117](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_windows.cpp#L117) | — | — | — | `std::runtime_error` |
| `dh::platform::namespace_definition::Streams::open(ProcessRequest, bool)` | [181](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_windows.cpp#L181), [186](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_windows.cpp#L186) | — | — | — | `std::runtime_error` |
| `dh::platform::namespace_definition::Streams::open_pipe(SECURITY_ATTRIBUTES)` | [203](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_windows.cpp#L203), [210](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_windows.cpp#L210) | — | — | — | `std::runtime_error` |
| `dh::platform::namespace_definition::make_job()` | [249](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_windows.cpp#L249) | — | — | — | `std::runtime_error` |
| `dh::platform::namespace_definition::job_empty(HANDLE)` | [261](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_windows.cpp#L261) | — | — | — | `std::runtime_error` |
| `dh::platform::namespace_definition::wait_for_exit(ProcessRequest, HANDLE, HANDLE, HANDLE)` | [314](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_windows.cpp#L314) | — | — | — | `std::runtime_error` |
| `dh::platform::namespace_definition::validate_private_streams(ProcessRequest)` | [351](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_windows.cpp#L351) | — | — | — | `std::invalid_argument` |
| `dh::platform::namespace_definition::start_process(ProcessRequest)` | [373](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_windows.cpp#L373), [386](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_windows.cpp#L386) | [383](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_windows.cpp#L383) | [379](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_windows.cpp#L379) | — | `std::runtime_error`, `(...)`, `rethrow` |
| `dh::platform::run_process(ProcessRequest)` | [395](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/process_windows.cpp#L395) | — | — | — | `std::runtime_error` |

### src/platform_services/private/windows_handle.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/windows_handle.hpp) · platform_services / CPP-10 · 1 noexcept

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `operator() (declaration)` | — | — | — | [9](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/platform_services/private/windows_handle.hpp#L9) | — |

### src/provisioning/private/archive_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/archive_windows.cpp) · provisioning / CPP-10 · 4 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::provisioning::detail::namespace_definition::invalid(std::string_view)` | [33](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/archive_windows.cpp#L33) | — | — | — | `Error` |
| `dh::provisioning::detail::namespace_definition::unpack_file(std::istream, fs::path, std::uint64_t, Cancellation)` | [195](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/archive_windows.cpp#L195), [207](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/archive_windows.cpp#L207), [218](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/archive_windows.cpp#L218) | — | — | — | `Error` |

### src/provisioning/private/handoff.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/handoff.cpp) · provisioning / CPP-10 · 3 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::provisioning::verify_machine_requirements(std::span<const DependencyInspection>)` | [14](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/handoff.cpp#L14) | — | — | — | `std::runtime_error` |
| `dh::provisioning::namespace_definition::verify_install_plan(std::span<const DependencyInspection>, std::span<const MachineInstallAction>)` | [37](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/handoff.cpp#L37) | — | — | — | `std::runtime_error` |
| `dh::provisioning::namespace_definition::verify_machine_scope(std::span<const PlannedDependency>, std::span<const DependencyInspection>)` | [55](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/handoff.cpp#L55) | — | — | — | `std::runtime_error` |

### src/provisioning/private/installer_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/installer_windows.cpp) · provisioning / CPP-10 · 6 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::provisioning::detail::namespace_definition::fail(std::string_view, DWORD)` | [47](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/installer_windows.cpp#L47) | — | — | — | `Error` |
| `dh::provisioning::detail::namespace_definition::limited_token(fs::path)` | [70](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/installer_windows.cpp#L70), [78](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/installer_windows.cpp#L78) | — | — | — | `Error` |
| `dh::provisioning::detail::namespace_definition::wait_for_installer(HANDLE, HANDLE, Cancellation)` | [207](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/installer_windows.cpp#L207), [210](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/installer_windows.cpp#L210) | — | — | — | `Error` |
| `dh::provisioning::detail::run_installer(fs::path, fs::path, fs::path, Cancellation)` | [261](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/installer_windows.cpp#L261) | — | — | — | `Error` |

### src/provisioning/private/machine_inputs_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_inputs_windows.cpp) · provisioning / CPP-10 · 9 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::provisioning::namespace_definition::LockedInputs::open(fs::path, bool, bool)` | [43](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_inputs_windows.cpp#L43), [56](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_inputs_windows.cpp#L56) | — | — | — | `Error` |
| `dh::provisioning::namespace_definition::LockedInputs::lock_parents(fs::path)` | [76](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_inputs_windows.cpp#L76), [86](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_inputs_windows.cpp#L86), [99](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_inputs_windows.cpp#L99) | — | — | — | `Error` |
| `dh::provisioning::namespace_definition::LockedInputs::lock_layout(fs::path, Cancellation)` | [114](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_inputs_windows.cpp#L114) | — | — | — | `Error` |
| `dh::provisioning::namespace_definition::InstallerScratch::InstallerScratch(fs::path)` | [135](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_inputs_windows.cpp#L135) | — | — | — | `Error` |
| `dh::provisioning::read_machine_install_profile(fs::path)` | [180](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_inputs_windows.cpp#L180), [187](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_inputs_windows.cpp#L187) | — | — | — | `Error` |

### src/provisioning/private/machine_journal_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_journal_windows.cpp) · provisioning / CPP-10 · 5 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::provisioning::namespace_definition::windows_boot()` | [86](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_journal_windows.cpp#L86), [92](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_journal_windows.cpp#L92), [98](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_journal_windows.cpp#L98) | — | — | — | `Error` |
| `dh::provisioning::namespace_definition::MachineJournal::read()` | [155](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_journal_windows.cpp#L155) | — | — | — | `Error` |
| `dh::provisioning::namespace_definition::MachineJournal::verify_key()` | [228](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_journal_windows.cpp#L228) | — | — | — | `Error` |

### src/provisioning/private/machine_phase_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp) · provisioning / CPP-10 · 12 throw, 5 catch, 3 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::provisioning::namespace_definition::inspect_component(MachineInstallAction, MachineProbe, bool)` | [35](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L35) | — | — | — | `Error` |
| `dh::provisioning::namespace_definition::verify_machine_authority()` | [45](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L45) | — | — | — | `Error` |
| `dh::provisioning::namespace_definition::verify_locked_phase::(const MachineInstallAction &action, const MachinePolicyReader &policy, const MachineProbe &probe, bool already_launched) -> MachineInstallResult (lambda at 127)` | [134](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L134) | [147](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L147) | [129](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L129) | — | `Error`, `(const Error &error)` |
| `dh::provisioning::detail::execute_machine_install(MachineInstallAction, MachineProbe, MachineLauncher, Cancellation, bool)` | [178](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L178), [190](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L190), [201](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L201) | [212](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L212), [217](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L217) | [171](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L171) | — | `Error`, `(const Error &error)`, `(const std::exception &error)` |
| `dh::provisioning::detail::verify_machine_install_inputs(MachineInstallAction, MachinePolicyReader, Cancellation)` | [234](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L234), [240](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L240), [246](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L246), [251](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L251) | — | — | — | `Error` |
| `dh::provisioning::run_machine_install_phase(std::span<const MachineComponent>, MachineInstallWork, Cancellation)` | — | [290](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L290), [295](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L295) | [272](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L272) | — | `(const Error &error)`, `(const std::exception &error)` |
| `dh::provisioning::detail::decode_machine_recovery(std::span<const unsigned long>)` | [309](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L309), [323](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_phase_windows.cpp#L323) | — | — | — | `Error` |

### src/provisioning/private/machine_process_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_process_windows.cpp) · provisioning / CPP-10 · 2 throw, 2 catch, 2 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::provisioning::namespace_definition::stop_tree(HANDLE)` | [172](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_process_windows.cpp#L172) | — | — | — | `Error` |
| `dh::provisioning::namespace_definition::collect_managed_install(HANDLE, HANDLE, HANDLE, Cancellation)` | — | [251](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_process_windows.cpp#L251), [259](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_process_windows.cpp#L259) | [225](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_process_windows.cpp#L225), [255](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_process_windows.cpp#L255) | — | `(const std::exception &error)`, `(const std::exception &stopping_error)` |
| `dh::provisioning::detail::run_machine_installer(MachineInstallRecipe, fs::path, Cancellation, std::function<void()>)` | [335](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_process_windows.cpp#L335) | — | — | — | `Error` |

### src/provisioning/private/machine_security_windows.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_security_windows.hpp) · provisioning / CPP-10 · 3 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::provisioning::detail::windows::win_error(std::string_view, DWORD)` | [39](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_security_windows.hpp#L39) | — | — | — | `Error` |
| `dh::provisioning::detail::windows::verify_acl(HANDLE, SE_OBJECT_TYPE, DWORD)` | [86](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_security_windows.hpp#L86), [113](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/machine_security_windows.hpp#L113) | — | — | — | `Error` |

### src/provisioning/private/payload_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/payload_windows.cpp) · provisioning / CPP-10 · 3 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::provisioning::detail::namespace_definition::verify_payload(fs::path, std::string_view, fs::path, Cancellation)` | [19](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/payload_windows.cpp#L19), [25](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/payload_windows.cpp#L25) | — | — | — | `Error` |
| `dh::provisioning::detail::inspect_managed_payload(environment::RequirementId, environment::Version, UnattendedInstaller, fs::path, fs::path, Cancellation)` | [54](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/payload_windows.cpp#L54) | — | — | — | `Error` |

### src/provisioning/private/preparation_preview.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/preparation_preview.cpp) · provisioning / CPP-10 · 6 throw, 4 catch, 3 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::provisioning::namespace_definition::resolve_staged(environment::RequirementId, environment::Version, StagedDirectory, fs::path, fs::path, Cancellation)` | [30](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/preparation_preview.cpp#L30), [36](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/preparation_preview.cpp#L36), [49](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/preparation_preview.cpp#L49) | — | — | — | `Error` |
| `dh::provisioning::detail::resolve_preparation_path(fs::path, fs::path)` | [89](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/preparation_preview.cpp#L89) | — | — | — | `Error` |
| `dh::provisioning::detail::resolve(environment::RequirementId, environment::Version, fs::path, Grants, Cancellation)` | [114](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/preparation_preview.cpp#L114), [120](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/preparation_preview.cpp#L120) | — | — | — | `Error` |
| `dh::provisioning::preview(environment::RequirementId, environment::VersionConstraint, fs::path, Grants)` | — | [161](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/preparation_preview.cpp#L161), [165](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/preparation_preview.cpp#L165) | [151](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/preparation_preview.cpp#L151) | — | `(const Error &error)`, `(const std::exception &error)` |
| `dh::provisioning::detail::select_machine_install(MachineComponent, environment::VersionConstraint, MachineInstallPolicy)` | — | [244](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/preparation_preview.cpp#L244) | [236](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/preparation_preview.cpp#L236) | — | `(const std::exception &error)` |
| `dh::provisioning::preview_machine_install(MachineComponent, environment::VersionConstraint, MachineInstallPolicy)` | — | [283](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/preparation_preview.cpp#L283) | [260](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/preparation_preview.cpp#L260) | — | `(const std::exception &error)` |

### src/provisioning/private/setup.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup.cpp) · provisioning / CPP-10 · 6 throw, 2 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::provisioning::activate_dependencies(std::span<const PlannedDependency>, std::span<const DependencyInspection>, std::string_view, RootReader, platform::ProcessContext, bool)` | [32](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup.cpp#L32), [41](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup.cpp#L41), [59](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup.cpp#L59) | — | — | — | `std::runtime_error` |
| `dh::provisioning::prepare_dependencies(std::span<const Action>, RootReader, GrantsReader, std::vector<PreparationRecord>, Cancellation)` | [84](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup.cpp#L84), [97](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup.cpp#L97), [103](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup.cpp#L103) | [94](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup.cpp#L94), [99](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup.cpp#L99) | [87](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup.cpp#L87) | — | `std::runtime_error`, `(const provisioning::Error &error)`, `rethrow`, `(const std::exception &error)` |

### src/provisioning/private/setup_host_posix.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_posix.cpp) · provisioning / CPP-10 · 5 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::provisioning::detail::inspect_managed_payload(environment::RequirementId, environment::Version, ManagedArchive, fs::path, fs::path, Cancellation)` | [16](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_posix.cpp#L16) | — | — | — | `Error` |
| `dh::provisioning::detail::inspect_managed_payload(environment::RequirementId, environment::Version, UnattendedInstaller, fs::path, fs::path, Cancellation)` | [23](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_posix.cpp#L23) | — | — | — | `Error` |
| `dh::provisioning::read_machine_install_profile(fs::path)` | [38](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_posix.cpp#L38) | — | — | — | `Error` |
| `dh::provisioning::detail::machine_layout_identity(fs::path, Cancellation)` | [60](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_posix.cpp#L60) | — | — | — | `Error` |
| `dh::provisioning::prepare(Action, fs::path, Grants, Cancellation)` | [65](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_posix.cpp#L65) | — | — | — | `Error` |

### src/provisioning/private/setup_host_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp) · provisioning / CPP-10 · 24 throw, 3 catch, 2 try, 1 noexcept

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::provisioning::namespace_definition::windows_error(std::string_view, fs::path, DWORD)` | [29](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L29) | — | — | — | `fs::filesystem_error` |
| `Handle (declaration)` | — | — | — | [48](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L48) | — |
| `dh::provisioning::namespace_definition::DirectoryPins::DirectoryPins(fs::path, bool)` | [91](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L91) | — | — | — | `Error` |
| `dh::provisioning::namespace_definition::acquire(fs::path, Cancellation)` | [117](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L117), [131](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L131) | — | — | — | `Error` |
| `dh::provisioning::namespace_definition::reclaim_workspace(fs::path)` | [213](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L213) | — | — | — | `Error` |
| `dh::provisioning::namespace_definition::start_workspace(fs::path)` | [239](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L239) | — | — | — | `Error` |
| `dh::provisioning::namespace_definition::reclaim_committed_workspace(fs::path)` | — | [249](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L249) | [245](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L245) | — | `(const std::exception &)` |
| `dh::provisioning::namespace_definition::reject_streams(fs::path)` | [280](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L280) | — | — | — | `Error` |
| `dh::provisioning::namespace_definition::inspect_tree(fs::path, bool, Cancellation, fs::path, bool, size_t)` | [320](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L320), [331](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L331), [336](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L336), [343](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L343) | — | — | — | `Error` |
| `dh::provisioning::namespace_definition::verify(Action, fs::path)` | [379](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L379) | — | — | — | `Error` |
| `dh::provisioning::namespace_definition::materialize(Action, fs::path, fs::path, Cancellation)` | [400](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L400) | — | — | — | `Error` |
| `dh::provisioning::detail::require_local_ntfs(fs::path)` | [427](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L427) | — | — | — | `Error` |
| `dh::provisioning::detail::check_cancellation(Cancellation)` | [435](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L435) | — | — | — | `Error` |
| `dh::provisioning::prepare(Action, fs::path, Grants, Cancellation)` | [486](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L486), [491](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L491), [502](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L502), [507](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L507), [517](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L517), [533](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L533), [541](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L541), [550](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L550), [554](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L554) | [548](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L548), [552](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L552) | [480](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/provisioning/private/setup_host_windows.cpp#L480) | — | `Error`, `fs::filesystem_error`, `(const Error &)`, `rethrow`, `(const std::exception &error)` |

### src/source_evidence/public/query.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/source_evidence/public/query.hpp) · source_evidence / CPP-10 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::source_control::cleanliness_name(Cleanliness)` | [30](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/source_evidence/public/query.hpp#L30) | — | — | — | `std::invalid_argument` |

### src/source_evidence/public/snapshot.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/source_evidence/public/snapshot.hpp) · source_evidence / CPP-10 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::source_control::state_name(State)` | [32](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/source_evidence/public/snapshot.hpp#L32) | — | — | — | `std::invalid_argument` |

### src/syntax/private/entry.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/syntax/private/entry.cpp) · syntax / CPP-09 · 2 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::syntax::namespace_definition::entry_kind(EntryDeclaration)` | [36](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/syntax/private/entry.cpp#L36) | — | — | — | `std::logic_error` |
| `dh::syntax::EntryParser::declaration(EntryNode)` | [139](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/syntax/private/entry.cpp#L139) | — | — | — | `std::logic_error` |

### src/syntax/private/entry_values.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/syntax/private/entry_values.cpp) · syntax / CPP-09 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::syntax::EntryParser::parse_value(Form, std::string_view)` | [96](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/syntax/private/entry_values.cpp#L96) | — | — | — | `std::logic_error` |

### src/syntax/private/lexer.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/syntax/private/lexer.cpp) · syntax / CPP-09 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::syntax::namespace_definition::token_name(SourceToken)` | [74](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/syntax/private/lexer.cpp#L74) | — | — | — | `std::logic_error` |

### src/syntax/private/source_text.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/syntax/private/source_text.cpp) · syntax / CPP-09 · 2 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::syntax::Lexer::variable_error(std::string_view, SourceLocation)` | [72](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/syntax/private/source_text.cpp#L72) | — | — | — | `std::invalid_argument` |
| `dh::syntax::Lexer::fail(std::string, SourceLocation)` | [82](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/syntax/private/source_text.cpp#L82) | — | — | — | `std::invalid_argument` |

### src/ugs/private/application_update.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/application_update.cpp) · ugs / CPP-11 · 10 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::ugs::namespace_definition::check_path(fs::path, fs::path)` | [32](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/application_update.cpp#L32) | — | — | — | `std::runtime_error` |
| `dh::ugs::namespace_definition::require_x64_application(fs::path)` | [77](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/application_update.cpp#L77), [85](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/application_update.cpp#L85) | — | — | — | `std::runtime_error` |
| `dh::ugs::namespace_definition::require_informational_version(fs::path, std::string)` | [96](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/application_update.cpp#L96) | — | — | — | `std::runtime_error` |
| `dh::ugs::namespace_definition::application_manifest(fs::path, fs::path, std::string, source_control::UgsApplicationSource, std::string, Checkpoint)` | [123](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/application_update.cpp#L123), [150](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/application_update.cpp#L150), [169](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/application_update.cpp#L169) | — | — | — | `std::runtime_error` |
| `dh::ugs::resume_application(fs::path, artifacts::UgsChannel, fs::path, fs::path, std::string_view, std::function<void()>, ApplicationPorts)` | [204](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/application_update.cpp#L204), [214](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/application_update.cpp#L214), [228](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/application_update.cpp#L228) | — | — | — | `std::invalid_argument`, `std::runtime_error` |

### src/ugs/private/config.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/config.cpp) · ugs / CPP-11 · 10 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::ugs::namespace_definition::require_depot_file(std::string_view, std::string_view)` | [40](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/config.cpp#L40) | — | — | — | `std::invalid_argument` |
| `dh::ugs::namespace_definition::archive_fields(std::string_view)` | [51](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/config.cpp#L51), [62](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/config.cpp#L62), [72](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/config.cpp#L72), [83](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/config.cpp#L83), [87](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/config.cpp#L87) | — | — | — | `invalid` |
| `dh::ugs::namespace_definition::observe_project_assignment(bool, bool, bool)` | [107](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/config.cpp#L107) | — | — | — | `std::invalid_argument` |
| `dh::ugs::namespace_definition::validate_editor_value(std::string_view, bool, bool, bool, bool, decltype(archive_fields({})), bool)` | [132](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/config.cpp#L132) | — | — | — | `std::invalid_argument` |
| `dh::ugs::namespace_definition::verify_project_section(std::string_view, std::string_view, std::optional<size_t>)` | [182](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/config.cpp#L182) | — | — | — | `std::invalid_argument` |
| `dh::ugs::configure_ugs_archive(std::string_view, std::string_view, std::string_view, UgsArchiveSyntax)` | [226](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/config.cpp#L226) | — | — | — | `std::invalid_argument` |

### src/ugs/private/editor_archive.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/editor_archive.cpp) · ugs / CPP-11 · 7 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::ugs::namespace_definition::retained_editor_files(json::Fields, fs::path, fs::path, std::function<void()>, EditorPayloadPath)` | [81](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/editor_archive.cpp#L81), [88](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/editor_archive.cpp#L88) | — | — | — | `std::invalid_argument` |
| `dh::ugs::resume_editor(fs::path, fs::path, ResolvedBuild, ResolvedEditorBundle, fs::path, fs::path, std::string_view, std::function<void()>, EditorPorts)` | [106](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/editor_archive.cpp#L106), [126](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/editor_archive.cpp#L126), [144](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/editor_archive.cpp#L144), [149](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/editor_archive.cpp#L149) | — | — | — | `std::runtime_error`, `std::invalid_argument` |
| `dh::ugs::export_editor(fs::path, fs::path, ResolvedEditorBundle, fs::path, artifacts::VerifiedProduct, bool, Checkpoint, source_control::InspectBoundEditor)` | [166](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/editor_archive.cpp#L166) | — | — | — | `std::runtime_error` |

### src/ugs/private/receipts.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/receipts.cpp) · ugs / CPP-11 · 2 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::ugs::detail::pinned_receipt(fs::path, fs::path, fs::path, std::string_view)` | [36](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/receipts.cpp#L36), [42](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/ugs/private/receipts.cpp#L42) | — | — | — | `std::invalid_argument` |

### src/unreal/private/build.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build.cpp) · unreal / CPP-11 · 4 throw, 2 catch, 2 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_detail::compile(UnrealTools, engine::BoundOperation, HostTarget, fs::path, fs::path, UnrealProcessContext)` | [12](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build.cpp#L12), [17](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build.cpp#L17), [30](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build.cpp#L30), [38](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build.cpp#L38) | [33](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build.cpp#L33), [48](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build.cpp#L48) | [25](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build.cpp#L25), [43](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build.cpp#L43) | — | `std::logic_error`, `std::runtime_error`, `(const std::exception &error)`, `rethrow`, `(const std::runtime_error &error)` |

### src/unreal/private/build_binding.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build_binding.cpp) · unreal / CPP-11 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_build_target_resolver::( const build::BuildSpecification &spec, const ResolvedPackageOptions &package) mutable (lambda at 14)` | [60](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build_binding.cpp#L60) | — | — | — | `std::invalid_argument` |

### src/unreal/private/build_evidence.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build_evidence.cpp) · unreal / CPP-11 · 12 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_detail::namespace_definition::manifest_text(fs::path)` | [30](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build_evidence.cpp#L30) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::xml_path(std::string_view)` | [63](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build_evidence.cpp#L63) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::manifest_products(fs::path)` | [83](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build_evidence.cpp#L83), [95](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build_evidence.cpp#L95), [102](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build_evidence.cpp#L102) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::manifest_receipt(std::set<fs::path>, std::string_view, fs::path, fs::path, bool)` | [129](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build_evidence.cpp#L129), [137](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build_evidence.cpp#L137) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::validate_receipt(metadata::Fields, fs::path, fs::path, ResolvedBuild, std::string_view, std::string_view)` | [156](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build_evidence.cpp#L156) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::require_binary(fs::path, fs::path, std::set<fs::path>)` | [166](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build_evidence.cpp#L166), [172](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build_evidence.cpp#L172) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::collect_binaries(BuildEvidence, metadata::Fields, std::set<fs::path>, fs::path, fs::path, std::string_view, bool)` | [219](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build_evidence.cpp#L219) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::collect_build_evidence(fs::path, ResolvedBuild, HostTarget, fs::path, fs::path)` | [256](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build_evidence.cpp#L256) | — | — | — | `std::runtime_error` |

### src/unreal/private/build_report.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build_report.cpp) · unreal / CPP-11 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_detail::namespace_definition::outcome_name(BuildOutcome)` | [25](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/build_report.cpp#L25) | — | — | — | `std::logic_error` |

### src/unreal/private/editor_bundle_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_bundle_windows.cpp) · unreal / CPP-11 · 14 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_detail::namespace_definition::check_version(metadata::Fields, std::int64_t)` | [177](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_bundle_windows.cpp#L177) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::inspect_modules(fs::path, std::string_view, std::set<std::string, std::less<>>)` | [197](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_bundle_windows.cpp#L197), [208](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_bundle_windows.cpp#L208), [219](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_bundle_windows.cpp#L219) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::require_binary(fs::path, fs::path)` | [232](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_bundle_windows.cpp#L232) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::receipt_relative(std::string_view, fs::path)` | [273](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_bundle_windows.cpp#L273) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::copy_runtime_file(fs::path, fs::path, fs::path, fs::path, std::function<void()>)` | [286](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_bundle_windows.cpp#L286), [296](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_bundle_windows.cpp#L296) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::stage_dependency(fs::path, fs::path, fs::path, fs::path, metadata::Fields, std::function<void()>)` | [365](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_bundle_windows.cpp#L365) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::collect_runtime(fs::path, fs::path, fs::path, fs::path, std::string_view, std::int64_t, std::function<void()>)` | [390](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_bundle_windows.cpp#L390) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::require_declared_modules(fs::path, std::set<std::string, std::less<>>)` | [423](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_bundle_windows.cpp#L423) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::EditorBundleVerification::verify(fs::path, fs::path, fs::path, fs::path, ResolvedBuild, ResolvedEditorBundle, EditorSourceEvidence, fs::path, std::function<void()>)` | [480](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_bundle_windows.cpp#L480), [498](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_bundle_windows.cpp#L498), [503](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_bundle_windows.cpp#L503) | — | — | — | `std::runtime_error` |

### src/unreal/private/editor_evidence.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_evidence.cpp) · unreal / CPP-11 · 12 throw, 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_detail::namespace_definition::open_evidence(fs::path, char)` | [33](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_evidence.cpp#L33) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::count_field(json::Fields, std::string_view)` | [51](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_evidence.cpp#L51) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::verify_log(std::istream, size_t)` | [101](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_evidence.cpp#L101), [109](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_evidence.cpp#L109) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::passed_with_warnings(json::Fields)` | [117](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_evidence.cpp#L117) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::verify_tests(std::vector<json::Fields>, json::Fields)` | [133](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_evidence.cpp#L133), [145](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_evidence.cpp#L145), [155](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_evidence.cpp#L155), [160](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_evidence.cpp#L160) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::report_count(std::string_view, std::istream)` | [175](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_evidence.cpp#L175), [182](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_evidence.cpp#L182), [188](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_evidence.cpp#L188) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::read_smoke_evidence(int, fs::path)` | — | [215](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_evidence.cpp#L215) | [207](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/editor_evidence.cpp#L207) | — | `(const std::runtime_error &failure)` |

### src/unreal/private/engine_discovery.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp) · unreal / CPP-11 · 11 throw, 5 catch, 4 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_discovery::native_platform(HostTarget)` | [26](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L26) | — | — | — | `std::invalid_argument` |
| `dh::unreal_discovery::namespace_definition::inspect_distribution(UnrealEngineLifecycle, fs::path)` | [78](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L78), [85](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L85), [99](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L99), [111](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L111) | [115](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L115) | [72](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L72) | — | `std::runtime_error`, `(const std::runtime_error &error)` |
| `dh::unreal_discovery::namespace_definition::observe_source(UnrealEngineLifecycle, source_control::EngineImport)` | — | [140](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L140), [144](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L144) | [134](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L134) | — | `(const fs::filesystem_error &)`, `(const std::runtime_error &error)` |
| `dh::unreal_discovery::namespace_definition::inspect_editor_module(UnrealEngineLifecycle, fs::path)` | — | [161](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L161) | [155](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L155) | — | `(const std::runtime_error &)` |
| `dh::unreal_discovery::namespace_definition::inspect_tool_paths(UnrealEngineLifecycle, NativePlatform, HostTarget, bool)` | — | [192](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L192) | [188](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L188) | — | `(const fs::filesystem_error &error)` |
| `namespace_definition::unreal_platform(dh::HostTarget)` | [325](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L325) | — | — | — | `std::logic_error` |
| `dh::locate(fs::path, HostTarget)` | [388](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L388), [393](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L393) | — | — | — | `std::runtime_error` |
| `dh::locate_program_tools(fs::path, HostTarget)` | [404](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L404) | — | — | — | `std::runtime_error` |
| `dh::unreal_distribution_name(UnrealBuildDistribution)` | [429](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L429) | — | — | — | `std::invalid_argument` |
| `dh::unreal_engine_state_name(UnrealEngineState)` | [446](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/engine_discovery.cpp#L446) | — | — | — | `std::invalid_argument` |

### src/unreal/private/environment.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/environment.cpp) · unreal / CPP-11 · 6 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::qualified_unreal_identity(QualifiedUnrealBuild)` | [291](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/environment.cpp#L291) | — | — | — | `std::logic_error` |
| `dh::resolve_unreal_environment(UnrealBuildIdentity, UnrealEnvironmentPlatform, UnrealEnvironmentPlatform, std::span<const Capability>, std::span<const environment::Recipe>, std::string_view, bool)` | [306](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/environment.cpp#L306), [318](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/environment.cpp#L318), [330](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/environment.cpp#L330) | — | — | — | `std::invalid_argument` |
| `dh::resolve_unreal_environment(std::filesystem::path, UnrealEnvironmentRequest, std::span<const environment::Recipe>, UnrealEngineLifecycle)` | [385](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/environment.cpp#L385), [406](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/environment.cpp#L406) | — | — | — | `std::runtime_error`, `std::invalid_argument` |

### src/unreal/private/environment_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/environment_windows.cpp) · unreal / CPP-11 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_discovery::readable_file(fs::path)` | [120](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/environment_windows.cpp#L120) | — | — | — | `std::runtime_error` |

### src/unreal/private/host_posix.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/host_posix.cpp) · unreal / CPP-11 · 2 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_detail::package_selected(UnrealTools, HostTarget, ResolvedBuild, ResolvedPackageOptions, std::filesystem::path, std::filesystem::path, std::optional<artifacts::VerifiedProduct>, UnrealProcessContext)` | [19](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/host_posix.cpp#L19) | — | — | — | `std::invalid_argument` |
| `dh::identify_unreal_environment(std::filesystem::path)` | [34](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/host_posix.cpp#L34) | — | — | — | `std::runtime_error` |

### src/unreal/private/operation_reports.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/operation_reports.cpp) · unreal / CPP-11 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_detail::build_graph_attribute(std::string_view)` | [26](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/operation_reports.cpp#L26) | — | — | — | `std::invalid_argument` |

### src/unreal/private/operations.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/operations.cpp) · unreal / CPP-11 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::namespace_definition::validate_package_binding(engine::LowerRequest)` | [20](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/operations.cpp#L20) | — | — | — | `std::invalid_argument` |

### src/unreal/private/ordinary_package.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ordinary_package.cpp) · unreal / CPP-11 · 12 throw, 2 catch, 2 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::namespace_definition::validate_named_receipt(unreal_target_metadata::Fields, ResolvedBuild, fs::path, fs::path, std::string_view, bool)` | [57](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ordinary_package.cpp#L57) | — | — | — | `std::runtime_error` |
| `dh::namespace_definition::named_package_receipt(UnrealTools, ResolvedBuild, HostTarget, fs::path, fs::path, fs::path, bool)` | [83](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ordinary_package.cpp#L83), [101](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ordinary_package.cpp#L101), [116](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ordinary_package.cpp#L116) | — | — | — | `std::runtime_error` |
| `dh::namespace_definition::package_variant(UnrealTools, ResolvedBuild, ResolvedPackageOptions, HostTarget, fs::path, fs::path, UnrealProcessContext)` | [198](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ordinary_package.cpp#L198), [213](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ordinary_package.cpp#L213), [245](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ordinary_package.cpp#L245) | [222](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ordinary_package.cpp#L222), [236](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ordinary_package.cpp#L236) | [208](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ordinary_package.cpp#L208), [218](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ordinary_package.cpp#L218) | — | `std::runtime_error`, `(const std::runtime_error &error)`, `(...)`, `rethrow` |
| `dh::unreal_detail::check_package_variant(build::BuildSpecification, ResolvedPackageOptions)` | [262](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ordinary_package.cpp#L262), [269](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ordinary_package.cpp#L269), [275](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ordinary_package.cpp#L275), [280](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ordinary_package.cpp#L280) | — | — | — | `std::invalid_argument` |
| `dh::unreal_detail::legacy_package_result(int, engine::LowerRequest)` | [305](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ordinary_package.cpp#L305) | — | — | — | `std::runtime_error` |

### src/unreal/private/package_inventory_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_inventory_windows.cpp) · unreal / CPP-11 · 12 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_detail::namespace_definition::read_io_store_toc(fs::path, std::uint64_t)` | [48](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_inventory_windows.cpp#L48) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::require_container_probe(std::string_view, std::string_view)` | [60](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_inventory_windows.cpp#L60) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::collect_stage_files(fs::path, StageInventory)` | [89](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_inventory_windows.cpp#L89), [108](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_inventory_windows.cpp#L108) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::take_payloads(fs::path, IoStoreToc, Payloads)` | [120](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_inventory_windows.cpp#L120), [136](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_inventory_windows.cpp#L136) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::StageInspector::add(std::map<std::string, PakPackage>, fs::path, std::string)` | [176](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_inventory_windows.cpp#L176) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::namespace_definition::StageInspector::inspect_io_store(std::set<fs::path>, fs::path, Payloads)` | [224](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_inventory_windows.cpp#L224) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::inspect_stage(dh::UnrealTools, fs::path, fs::path, std::string_view, SelectedPackageBuild, dh::PackageContainer, StageInventory, dh::UnrealProcessContext)` | [259](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_inventory_windows.cpp#L259), [267](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_inventory_windows.cpp#L267), [282](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_inventory_windows.cpp#L282), [289](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_inventory_windows.cpp#L289) | — | — | — | `std::runtime_error` |

### src/unreal/private/package_product.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_product.hpp) · unreal / CPP-11 · 4 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_detail::package_container_name(dh::PackageContainer)` | [22](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_product.hpp#L22) | — | — | — | `std::logic_error` |
| `dh::unreal_detail::require_selected_build(bool, bool, ResolvedPackageOptions)` | [33](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_product.hpp#L33), [39](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_product.hpp#L39) | — | — | — | `std::invalid_argument` |
| `dh::unreal_detail::StrictPackageVerification::product(fs::path, fs::path, build::Identity, artifacts::FileInventory, ResolvedPackageOptions, std::string, PackageContainer, bool, std::optional<artifacts::ContentQualification>, std::optional<source_control::EngineImport>, std::int64_t)` | [76](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_product.hpp#L76) | — | — | — | `std::runtime_error` |

### src/unreal/private/package_project_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_project_windows.cpp) · unreal / CPP-11 · 7 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_detail::create_fresh_directory(fs::path)` | [12](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_project_windows.cpp#L12) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::write_evidence(fs::path, std::string_view)` | [23](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_project_windows.cpp#L23) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::read_evidence(fs::path)` | [34](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_project_windows.cpp#L34) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::copy_package_tree(fs::path, fs::path)` | [63](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_project_windows.cpp#L63) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::prepare_package_project(fs::path, fs::path, dh::ResolvedPackageOptions)` | [94](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_project_windows.cpp#L94), [103](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_project_windows.cpp#L103) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::require_supported_dependencies(dh::PackageGraph, dh::ExpectedPackages)` | [149](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_project_windows.cpp#L149) | — | — | — | `std::runtime_error` |

### src/unreal/private/package_target_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_target_windows.cpp) · unreal / CPP-11 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_detail::staged_game(fs::path, fs::path, dh::ResolvedBuild)` | [118](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_target_windows.cpp#L118) | — | — | — | `std::runtime_error` |

### src/unreal/private/package_tools_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_tools_windows.cpp) · unreal / CPP-11 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_detail::invoke(fs::path, std::string, fs::path, std::vector<std::string>, dh::UnrealProcessContext, unsigned)` | [23](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_tools_windows.cpp#L23) | — | — | — | `std::runtime_error` |

### src/unreal/private/package_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_windows.cpp) · unreal / CPP-11 · 5 throw, 5 catch, 5 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::validate_unreal_package_output(fs::path, fs::path)` | [21](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_windows.cpp#L21) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::require_plain_path(fs::path)` | [43](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_windows.cpp#L43) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::PackageProducts::cook()` | [85](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_windows.cpp#L85) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::PackageProducts::inspect()` | — | [133](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_windows.cpp#L133) | [129](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_windows.cpp#L129) | — | `(const std::exception &e)` |
| `dh::unreal_detail::PackageProducts::qualify_target(fs::path, build::Identity, bool)` | — | [174](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_windows.cpp#L174) | [159](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_windows.cpp#L159) | — | `(const std::exception &error)` |
| `dh::unreal_detail::PackageProducts::boot()` | [194](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_windows.cpp#L194) | [205](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_windows.cpp#L205) | [188](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_windows.cpp#L188) | — | `std::runtime_error`, `(const std::exception &e)` |
| `dh::unreal_detail::PackageProducts::evaluate_policy(build::Identity, std::optional<ContentReport>)` | — | [248](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_windows.cpp#L248) | [243](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_windows.cpp#L243) | — | `(const std::exception &error)` |
| `dh::unreal_detail::PackageProducts::verify(build::Identity, std::optional<ContentReport>, std::optional<source_control::EngineImport>, source_control::InspectProject)` | [269](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_windows.cpp#L269) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::package_selected(UnrealTools, HostTarget, ResolvedBuild, ResolvedPackageOptions, fs::path, fs::path, std::optional<dh::artifacts::VerifiedProduct>, UnrealProcessContext)` | — | [315](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_windows.cpp#L315) | [311](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/package_windows.cpp#L311) | — | `(const std::exception &error)` |

### src/unreal/private/packaging_discovery_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/packaging_discovery_windows.cpp) · unreal / CPP-11 · 2 throw, 3 catch, 3 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_discovery::selected_package_build(fs::path, dh::HostTarget, std::optional<dh::source_control::EngineImport>, dh::source_control::InspectEngine)` | — | [217](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/packaging_discovery_windows.cpp#L217) | [208](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/packaging_discovery_windows.cpp#L208) | — | `(const std::runtime_error &)` |
| `dh::identify_unreal_environment(fs::path)` | [249](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/packaging_discovery_windows.cpp#L249), [269](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/packaging_discovery_windows.cpp#L269) | [247](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/packaging_discovery_windows.cpp#L247) | [241](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/packaging_discovery_windows.cpp#L241) | — | `(const std::runtime_error &error)`, `std::runtime_error` |
| `dh::unreal_package_adapter(fs::path, HostTarget, source_control::InspectEngine)` | — | [303](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/packaging_discovery_windows.cpp#L303) | [281](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/packaging_discovery_windows.cpp#L281) | — | `(const std::runtime_error &)` |

### src/unreal/private/prerequisite_inspection_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/prerequisite_inspection_windows.cpp) · unreal / CPP-11 · 2 catch, 2 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::observe_unreal_requirement(fs::path, environment::RequirementId, environment::VersionConstraint, UnrealDotnetScope)` | — | [384](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/prerequisite_inspection_windows.cpp#L384) | [335](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/prerequisite_inspection_windows.cpp#L335) | — | `(const std::runtime_error &error)` |
| `dh::observe_unreal_source_requirement(UnrealEngineLifecycle, environment::RequirementId, environment::VersionConstraint, UnrealSourceProbeScope)` | — | [403](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/prerequisite_inspection_windows.cpp#L403) | [399](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/prerequisite_inspection_windows.cpp#L399) | — | `(const std::runtime_error &error)` |

### src/unreal/private/project_discovery.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/project_discovery.cpp) · unreal / CPP-11 · 4 throw, 3 catch, 3 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_discovery::namespace_definition::populated(metadata::Fields, std::string_view)` | [46](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/project_discovery.cpp#L46) | — | — | — | `std::runtime_error` |
| `dh::unreal_discovery::namespace_definition::read_native_target(fs::path, std::string_view, ProjectEvidence)` | — | [68](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/project_discovery.cpp#L68) | [56](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/project_discovery.cpp#L56) | — | `(const std::runtime_error &)` |
| `dh::unreal_discovery::namespace_definition::check_descriptor_version(metadata::Fields)` | [171](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/project_discovery.cpp#L171) | — | — | — | `std::runtime_error` |
| `dh::unreal_discovery::namespace_definition::read_project_descriptor(fs::path)` | [179](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/project_discovery.cpp#L179) | — | — | — | `std::runtime_error` |
| `dh::unreal_discovery::project_descriptor_kind(fs::path)` | — | [206](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/project_discovery.cpp#L206) | [201](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/project_discovery.cpp#L201) | — | `(const std::runtime_error &)` |
| `dh::unreal_discovery::inspect_project(fs::path)` | — | [247](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/project_discovery.cpp#L247) | [215](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/project_discovery.cpp#L215) | — | `(const std::runtime_error &error)` |
| `dh::discover_unreal_project(fs::path)` | [280](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/project_discovery.cpp#L280) | — | — | — | `std::invalid_argument` |

### src/unreal/private/source_package_expectations.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_package_expectations.cpp) · unreal / CPP-11 · 10 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::expected_packages(PackageGraph, PackageReasons, PackageReasons)` | [16](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_package_expectations.cpp#L16) | — | — | — | `std::runtime_error` |
| `dh::expected_packages::(const PackageReasons &roots, bool required) (lambda at 20)` | [27](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_package_expectations.cpp#L27), [38](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_package_expectations.cpp#L38) | — | — | — | `std::runtime_error` |
| `dh::namespace_definition::RegistryRows::consume(std::string_view)` | [114](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_package_expectations.cpp#L114) | — | — | — | `std::runtime_error` |
| `dh::namespace_definition::RegistryRows::begin_node(std::string_view)` | [132](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_package_expectations.cpp#L132) | — | — | — | `std::runtime_error` |
| `dh::source_package_graph(std::istream)` | [206](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_package_expectations.cpp#L206) | — | — | — | `std::runtime_error` |
| `dh::cook_list_packages(std::string_view, PackageReasons)` | [231](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_package_expectations.cpp#L231), [238](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_package_expectations.cpp#L238), [255](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_package_expectations.cpp#L255), [264](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_package_expectations.cpp#L264) | — | — | — | `std::runtime_error` |

### src/unreal/private/source_setup.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_setup.cpp) · unreal / CPP-11 · 10 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::reinspect_unreal_source(UnrealEngineLifecycle, HostTarget)` | [253](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_setup.cpp#L253) | — | — | — | `std::runtime_error` |
| `dh::namespace_definition::run_source_setup_actions(fs::path, fs::path, fs::path, UnrealProcessContext, std::span<const EngineSetupAction>, std::vector<EngineSetupAction>, auto, auto)` | [327](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_setup.cpp#L327), [334](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_setup.cpp#L334), [341](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_setup.cpp#L341) | — | — | — | `std::runtime_error` |
| `dh::prepare_unreal_source(UnrealEngineLifecycle, HostTarget, std::span<const Operation>, std::span<const EngineSetupAction>, fs::path, UnrealProcessContext, VerifySourcePrerequisites)` | [354](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_setup.cpp#L354), [378](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_setup.cpp#L378) | — | — | — | `std::logic_error`, `std::runtime_error` |
| `dh::prepare_unreal_source (lambda at 357)` | [360](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_setup.cpp#L360) | — | — | — | `std::runtime_error` |
| `dh::prepare_unreal_source (lambda at 363)` | [369](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_setup.cpp#L369) | — | — | — | `std::runtime_error` |
| `dh::prepare_unreal_source (lambda at 386)` | [392](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_setup.cpp#L392), [402](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/source_setup.cpp#L402) | — | — | — | `std::runtime_error` |

### src/unreal/private/staged_package_listings.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp) · unreal / CPP-11 · 24 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `namespace_definition::staged_package_id(std::string_view, std::string_view)` | [95](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L95) | — | — | — | `std::runtime_error` |
| `namespace_definition::listing_number(std::string_view)` | [105](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L105) | — | — | — | `std::runtime_error` |
| `namespace_definition::checked_pak_mount(std::string_view)` | [143](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L143) | — | — | — | `std::runtime_error` |
| `namespace_definition::pak_entry_name(std::string_view)` | [168](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L168), [177](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L177), [183](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L183) | — | — | — | `std::runtime_error` |
| `namespace_definition::record_pak_package(std::string_view, std::string, std::string_view, std::map<std::string, dh::PakPackage>, std::set<std::string>)` | [201](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L201), [221](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L221) | — | — | — | `std::runtime_error` |
| `namespace_definition::io_store_row(std::string_view)` | [254](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L254) | — | — | — | `std::runtime_error` |
| `namespace_definition::verify_io_store_chunk(IoStoreRow, std::string_view, std::span<const std::uint64_t>, std::set<std::string>)` | [296](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L296) | — | — | — | `std::runtime_error` |
| `namespace_definition::record_io_store_export(IoStoreRow, std::string_view, std::string_view, std::map<std::string, dh::PakPackage>)` | [326](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L326) | — | — | — | `std::runtime_error` |
| `namespace_definition::verify_io_store_path(IoStoreRow, std::string_view, bool, bool)` | [336](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L336), [343](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L343), [352](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L352) | — | — | — | `std::runtime_error` |
| `namespace_definition::verify_pak_listing(std::string_view, size_t, std::optional<size_t>, std::map<std::string, dh::PakPackage>, std::set<std::string>)` | [364](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L364), [371](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L371) | — | — | — | `std::runtime_error` |
| `dh::package_id(std::string_view)` | [386](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L386) | — | — | — | `std::runtime_error` |
| `dh::require_unreal_game_map(std::string_view)` | [430](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L430) | — | — | — | `std::runtime_error` |
| `dh::parse_pak_listing(std::string_view, std::string_view, PakListingFormat)` | [483](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L483), [496](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L496), [512](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L512) | — | — | — | `std::runtime_error` |
| `dh::parse_io_store_listing(std::string_view, std::string_view, std::string_view, std::uint32_t, std::span<const std::uint64_t>)` | [531](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L531), [553](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L553), [561](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/staged_package_listings.cpp#L561) | — | — | — | `std::runtime_error` |

### src/unreal/private/stock_targets.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/stock_targets.cpp) · unreal / CPP-11 · 1 throw, 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_discovery::relative_evidence_path(std::string_view)` | [21](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/stock_targets.cpp#L21) | — | — | — | `std::runtime_error` |
| `dh::unreal_discovery::inspect_stock(fs::path, NativePlatform, std::string_view)` | — | [90](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/stock_targets.cpp#L90) | [83](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/stock_targets.cpp#L83) | — | `(const std::runtime_error &)` |

### src/unreal/private/target_metadata.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp) · unreal / CPP-11 · 23 throw, 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_target_metadata::namespace_definition::Tokens::advance()` | [102](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L102), [125](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L125) | — | — | — | `std::runtime_error` |
| `dh::unreal_target_metadata::namespace_definition::Tokens::expect(std::initializer_list<std::string_view>)` | [156](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L156) | — | — | — | `std::runtime_error` |
| `dh::unreal_target_metadata::namespace_definition::Tokens::identifier()` | [165](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L165) | — | — | — | `std::runtime_error` |
| `dh::unreal_target_metadata::namespace_definition::Tokens::module()` | [177](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L177) | — | — | — | `std::runtime_error` |
| `dh::unreal_target_metadata::namespace_definition::read_imports(Tokens)` | [204](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L204) | — | — | — | `std::runtime_error` |
| `dh::unreal_target_metadata::namespace_definition::read_attributes(Tokens, TargetRules)` | [222](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L222), [244](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L244), [251](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L251) | — | — | — | `std::runtime_error` |
| `dh::unreal_target_metadata::namespace_definition::read_program_member(Tokens, std::string_view, TargetRules)` | [287](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L287), [307](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L307) | — | — | — | `std::runtime_error` |
| `dh::unreal_target_metadata::namespace_definition::validate_rules_result(bool, Tokens, std::set<std::string_view>, TargetRules)` | [317](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L317) | — | — | — | `std::runtime_error` |
| `dh::unreal_target_metadata::namespace_definition::read_rules(std::string_view, std::string_view)` | [325](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L325), [371](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L371), [388](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L388) | — | — | — | `std::runtime_error` |
| `dh::unreal_target_metadata::namespace_definition::row_fields(std::string_view)` | [416](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L416), [426](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L426), [434](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L434), [442](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L442) | — | — | — | `std::runtime_error` |
| `dh::unreal_target_metadata::target_rules(std::string_view, std::string_view)` | — | [473](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L473) | [469](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L469) | — | `(const std::runtime_error &)` |
| `dh::unreal_target_metadata::namespace_definition::parse_installed_variant(std::string_view, std::string_view)` | [492](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L492), [509](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L509) | — | — | — | `std::runtime_error` |
| `dh::unreal_target_metadata::installed_variants(std::string_view, std::string_view)` | [564](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L564), [570](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/target_metadata.cpp#L570) | — | — | — | `std::runtime_error` |

### src/unreal/private/targets.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/targets.cpp) · unreal / CPP-11 · 1 throw, 4 catch, 4 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::namespace_definition::check_installed_overrides(fs::path, NativePlatform)` | [52](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/targets.cpp#L52) | — | — | — | `std::runtime_error` |
| `dh::namespace_definition::inspect_engine(fs::path, HostTarget, NativePlatform, source_control::EngineImport, source_control::InspectEngine)` | — | [72](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/targets.cpp#L72) | [66](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/targets.cpp#L66) | — | `(const std::runtime_error &error)` |
| `dh::namespace_definition::inspect_variant(BuildSpecification, HostTarget, EngineEvidence, fs::path, NativePlatform, ProjectEvidence, StockTargets, std::string_view)` | — | [358](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/targets.cpp#L358), [407](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/targets.cpp#L407) | [354](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/targets.cpp#L354), [363](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/targets.cpp#L363) | — | `(const std::invalid_argument &error)`, `(const std::runtime_error &error)` |
| `dh::UnrealTargetDiscovery::qualify(BuildSpecification)` | — | [525](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/targets.cpp#L525) | [498](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/targets.cpp#L498) | — | `(const std::invalid_argument &error)` |

### src/unreal/private/tool_commands.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/tool_commands.cpp) · unreal / CPP-11 · 2 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_detail::build_arguments(UnrealTools, ResolvedBuild, HostTarget, fs::path, fs::path)` | [26](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/tool_commands.cpp#L26) | — | — | — | `std::logic_error` |
| `dh::unreal_detail::package_variant_arguments(ResolvedBuild, HostTarget, fs::path, fs::path, fs::path)` | [84](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/tool_commands.cpp#L84) | — | — | — | `std::logic_error` |

### src/unreal/private/ugs_editor_build_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ugs_editor_build_windows.cpp) · unreal / CPP-11 · 6 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_detail::check_ugs_editor_path(fs::path, fs::path)` | [17](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ugs_editor_build_windows.cpp#L17) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::build_ugs_editor(fs::path, fs::path, ResolvedBuild, ResolvedEditorBundle, fs::path, UnrealProcessContext, std::function<void()>, source_control::InspectBoundEditor)` | [108](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ugs_editor_build_windows.cpp#L108), [113](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ugs_editor_build_windows.cpp#L113), [135](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ugs_editor_build_windows.cpp#L135), [141](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ugs_editor_build_windows.cpp#L141), [151](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ugs_editor_build_windows.cpp#L151) | — | — | — | `std::runtime_error` |

### src/unreal/private/ugs_tools_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ugs_tools_windows.cpp) · unreal / CPP-11 · 5 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::unreal_detail::run_tool(fs::path, std::vector<std::string>, fs::path, fs::path, UnrealProcessContext)` | [15](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ugs_tools_windows.cpp#L15) | — | — | — | `std::runtime_error` |
| `dh::unreal_detail::prepare_ugs_dependencies(fs::path, fs::path, fs::path, UnrealProcessContext)` | [30](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ugs_tools_windows.cpp#L30), [38](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ugs_tools_windows.cpp#L38) | — | — | — | `std::invalid_argument` |
| `dh::unreal_detail::publish_ugs_application_tools(fs::path, fs::path, fs::path, std::string, UnrealProcessContext)` | [69](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ugs_tools_windows.cpp#L69), [85](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/private/ugs_tools_windows.cpp#L85) | — | — | — | `std::runtime_error` |

### src/unreal/public/adapter.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/public/adapter.hpp) · unreal / CPP-11 · 2 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::verify_package_source(std::filesystem::path, ResolvedPackageOptions, source_control::InspectProject)` | [56](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/public/adapter.hpp#L56), [62](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/unreal/public/adapter.hpp#L62) | — | — | — | `std::runtime_error` |

### src/workflow/private/capabilities.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/capabilities.cpp) · workflow / CPP-09 · 4 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::capability_name(Capability)` | [35](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/capabilities.cpp#L35) | — | — | — | `std::logic_error` |
| `dh::&resolve_adapter(std::span<const EngineAdapter> adapters, std::string_view provider, SourceLocation source)` | [44](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/capabilities.cpp#L44) | — | — | — | `std::invalid_argument` |
| `dh::workflow_detail::operation_capability(Operation)` | [75](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/capabilities.cpp#L75) | — | — | — | `std::logic_error` |
| `dh::workflow_detail::require_step_capabilities(Step, EngineAdapter, ResolvedStep)` | [140](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/capabilities.cpp#L140) | — | — | — | `std::invalid_argument` |

### src/workflow/private/eligibility.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp) · workflow / CPP-09 · 17 throw, 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::workflow_detail::bind_publish_store(Definition, Step)` | [21](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L21), [33](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L33) | — | — | — | `std::invalid_argument` |
| `dh::workflow_detail::require_game_package_producer(Step, Step)` | [50](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L50) | — | — | — | `std::invalid_argument` |
| `dh::workflow_detail::bind_archive_publication(Step, Step, StorePlanningFacts)` | [63](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L63), [73](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L73) | — | — | — | `std::invalid_argument` |
| `dh::workflow_detail::resolve_publication(PlanStepContext, ResolvedStep)` | [96](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L96) | — | — | — | `std::invalid_argument` |
| `dh::bind_build_request(Step, HostTarget)` | [171](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L171) | [154](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L154) | [150](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L150) | — | `(const std::invalid_argument &error)`, `std::invalid_argument` |
| `dh::workflow_detail::bind_secret(Definition, Located<std::string>)` | [182](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L182), [189](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L189) | — | — | — | `std::invalid_argument` |
| `dh::workflow_detail::bind_secret(Definition, Step)` | [200](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L200) | — | — | — | `std::invalid_argument` |
| `dh::workflow_detail::namespace_definition::validate_publication(Definition, std::vector<Step>, size_t, Step, HostTarget, PlanningPolicy)` | [218](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L218) | — | — | — | `std::invalid_argument` |
| `dh::workflow_detail::namespace_definition::validate_setup(Step, size_t, bool)` | [234](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L234), [239](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L239) | — | — | — | `std::invalid_argument` |
| `dh::workflow_detail::namespace_definition::validate_product_step(Definition, std::vector<Step>, size_t, HostTarget, PlanningPolicy)` | [251](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L251), [260](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L260) | — | — | — | `std::invalid_argument` |
| `dh::workflow_detail::validate_workflow_steps(Definition, std::vector<Step>, HostTarget, PlanningPolicy)` | [296](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L296) | — | — | — | `std::invalid_argument` |
| `dh::validate_bindings(Definition, HostTarget, PlanningPolicy)` | [321](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/eligibility.cpp#L321) | — | — | — | `std::invalid_argument` |

### src/workflow/private/environment_requirements.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/environment_requirements.cpp) · workflow / CPP-09 · 6 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::status_name(EnvironmentPlanStatus)` | [75](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/environment_requirements.cpp#L75) | — | — | — | `std::logic_error` |
| `dh::disposition_name(DependencyDisposition)` | [94](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/environment_requirements.cpp#L94) | — | — | — | `std::logic_error` |
| `dh::workflow_detail::bind_pipeline_environment(Definition, Pipeline)` | [115](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/environment_requirements.cpp#L115) | — | — | — | `std::invalid_argument` |
| `dh::workflow_detail::validate_environment_recipe(Definition, std::span<const environment::Recipe>, environment::RecipeId)` | [152](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/environment_requirements.cpp#L152), [164](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/environment_requirements.cpp#L164), [192](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/environment_requirements.cpp#L192) | — | — | — | `std::invalid_argument` |

### src/workflow/private/package_binding.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/package_binding.cpp) · workflow / CPP-09 · 11 throw, 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::build_context_value(BuildContextVariable, std::string_view, build::Identity, PackageNamingEvidence)` | [37](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/package_binding.cpp#L37) | — | — | — | `std::logic_error` |
| `dh::workflow_detail::bind_scene(Definition, SceneReference)` | [103](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/package_binding.cpp#L103) | — | — | — | `std::invalid_argument` |
| `dh::workflow_detail::validate_package_name(std::string_view, SourceLocation)` | [117](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/package_binding.cpp#L117) | [115](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/package_binding.cpp#L115) | [111](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/package_binding.cpp#L111) | — | `(const std::invalid_argument &error)`, `std::invalid_argument` |
| `dh::workflow_detail::resolve_package_name(Step, EngineResource, ResolvedBuild, PackageNamingRules, PackageNamingEvidence, ResolvedPackageOptions)` | [161](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/package_binding.cpp#L161) | — | — | — | `std::invalid_argument` |
| `dh::workflow_detail::resolve_package_name::(const ContextInterpolation &part) (lambda at 164)` | [176](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/package_binding.cpp#L176) | — | — | — | `std::invalid_argument` |
| `dh::workflow_detail::namespace_definition::bind_scenes(Definition, PackageOptions, ResolvedPackageOptions)` | [192](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/package_binding.cpp#L192), [205](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/package_binding.cpp#L205) | — | — | — | `std::invalid_argument` |
| `dh::workflow_detail::namespace_definition::bind_boot(Definition, PackageOptions, ResolvedPackageOptions)` | [239](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/package_binding.cpp#L239) | — | — | — | `std::invalid_argument` |
| `dh::workflow_detail::bind_package(Definition, PackageOptions)` | [253](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/package_binding.cpp#L253), [275](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/package_binding.cpp#L275), [284](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/package_binding.cpp#L284) | — | — | — | `std::invalid_argument` |

### src/workflow/private/plan_identity.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/plan_identity.cpp) · workflow / CPP-09 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::host_target_name(HostTarget)` | [51](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/plan_identity.cpp#L51) | — | — | — | `std::logic_error` |

### src/workflow/private/planning.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/planning.cpp) · workflow / CPP-09 · 3 throw, 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::namespace_definition::qualify_step_build(Step, ResolvedStep, QualifyBuildTarget)` | [22](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/planning.cpp#L22), [32](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/planning.cpp#L32) | [30](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/planning.cpp#L30) | [25](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/planning.cpp#L25) | — | `std::invalid_argument`, `(const std::invalid_argument &error)` |
| `dh::plan(Definition, std::string_view, std::span<const EngineAdapter>, HostTarget, PlanningOptions)` | [71](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/planning.cpp#L71) | — | — | — | `std::invalid_argument` |

### src/workflow/private/planning_context.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/planning_context.hpp) · workflow / CPP-09 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::workflow_detail::fail_reference(Definition, SymbolKind, std::string_view, SourceLocation, auto)` | [73](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/planning_context.hpp#L73) | — | — | — | `std::invalid_argument` |

### src/workflow/private/step_ordering.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/step_ordering.cpp) · workflow / CPP-09 · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::workflow_detail::workflow_steps(Definition, std::string_view)` | [37](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/step_ordering.cpp#L37) | — | — | — | `std::invalid_argument` |

### src/workflow/private/step_resolution.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/step_resolution.cpp) · workflow / CPP-09 · 3 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::workflow_detail::attach_build_target(ResolvedBuild, std::string)` | [9](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/step_resolution.cpp#L9) | — | — | — | `std::invalid_argument` |
| `dh::workflow_detail::select_editor_bundle(PlanStepContext)` | [23](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/step_resolution.cpp#L23) | — | — | — | `std::invalid_argument` |
| `dh::workflow_detail::attach_bundle_target(Step, EditorBundleSelection, ResolvedStep, std::string)` | [35](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/src/workflow/private/step_resolution.cpp#L35) | — | — | — | `std::invalid_argument` |

### tests/artifacts_test/private/product_test.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/artifacts_test/private/product_test.cpp) · artifacts_test (MSTest / fixture) · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `tests::TEST_METHOD::lambda_expression (lambda at 106)` | [106](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/artifacts_test/private/product_test.cpp#L106) | — | — | — | `std::runtime_error` |

### tests/artifacts_test/private/publication_policy_test.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/artifacts_test/private/publication_policy_test.cpp) · artifacts_test (MSTest / fixture) · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `tests::namespace_definition::RecordedDrop::verify (lambda at 33)` | [37](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/artifacts_test/private/publication_policy_test.cpp#L37) | — | — | — | `std::runtime_error` |

### tests/artifacts_test/private/zip_test.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/artifacts_test/private/zip_test.cpp) · artifacts_test (MSTest / fixture) · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `tests::TEST_METHOD::lambda_expression (lambda at 163)` | [166](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/artifacts_test/private/zip_test.cpp#L166) | — | — | — | `std::runtime_error` |

### tests/artifacts_test/support/archive_fixture.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/artifacts_test/support/archive_fixture.hpp) · artifacts_test (MSTest / fixture) · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `tests::write(fs::path, std::string_view)` | [35](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/artifacts_test/support/archive_fixture.hpp#L35) | — | — | — | `std::runtime_error` |

### tests/cli_test/private/command_line_test.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/cli_test/private/command_line_test.cpp) · cli_test (MSTest / fixture) · 2 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::cli::tests::TEST_METHOD::(const application::WorkflowCommand &request) -> application::DoctorPresentation (lambda at 89)` | [92](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/cli_test/private/command_line_test.cpp#L92) | — | — | — | `std::runtime_error` |
| `dh::cli::tests::TEST_METHOD::(const application::WorkflowCommand &request) -> application::WorkflowPresentation (lambda at 94)` | [96](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/cli_test/private/command_line_test.cpp#L96) | — | — | — | `std::invalid_argument` |

### tests/directory_test/private/artifact_archive_delivery_test.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/directory_test/private/artifact_archive_delivery_test.cpp) · directory_test (MSTest / fixture) · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `tests::TEST_METHOD::lambda_expression (lambda at 111)` | [114](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/directory_test/private/artifact_archive_delivery_test.cpp#L114) | — | — | — | `std::runtime_error` |

### tests/directory_test/private/publication_test.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/directory_test/private/publication_test.cpp) · directory_test (MSTest / fixture) · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `tests::TEST_METHOD::lambda_expression (lambda at 272)` | [276](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/directory_test/private/publication_test.cpp#L276) | — | — | — | `std::runtime_error` |

### tests/directory_test/private/worker_delivery_test_windows.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/directory_test/private/worker_delivery_test_windows.cpp) · directory_test (MSTest / fixture) · 2 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `tests::TEST_METHOD (lambda at 125)` | [131](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/directory_test/private/worker_delivery_test_windows.cpp#L131), [166](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/directory_test/private/worker_delivery_test_windows.cpp#L166) | — | — | — | `std::runtime_error` |

### tests/execution_test/private/step_execution_test.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/execution_test/private/step_execution_test.cpp) · execution_test (MSTest / fixture) · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::execution::TEST_METHOD::(Step &) -> int (lambda at 65)` | [67](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/execution_test/private/step_execution_test.cpp#L67) | — | — | — | `std::invalid_argument` |

### tests/language_test/private/definition_binding_test.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/language_test/private/definition_binding_test.cpp) · language_test (MSTest / fixture) · 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `namespace_definition::expect_diagnostic(Action, std::string_view)` | — | [443](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/language_test/private/definition_binding_test.cpp#L443) | [439](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/language_test/private/definition_binding_test.cpp#L439) | — | `(const std::invalid_argument &issue)` |

### tests/platform_fixture/private/host_probe.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/platform_fixture/private/host_probe.cpp) · platform_fixture (MSTest / fixture) · 3 catch, 3 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `namespace_definition::verify_launch_failures(fs::path, fs::path)` | — | [113](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/platform_fixture/private/host_probe.cpp#L113), [131](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/platform_fixture/private/host_probe.cpp#L131) | [108](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/platform_fixture/private/host_probe.cpp#L108), [127](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/platform_fixture/private/host_probe.cpp#L127) | — | `(const std::runtime_error &error)`, `(const std::runtime_error &)` |
| `namespace_definition::exercise(fs::path, fs::path, std::string_view)` | — | [187](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/platform_fixture/private/host_probe.cpp#L187) | [183](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/platform_fixture/private/host_probe.cpp#L183) | — | `(const std::runtime_error &error)` |

### tests/provisioning_test/private/preparation_test.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/provisioning_test/private/preparation_test.cpp) · provisioning_test (MSTest / fixture) · 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `tests::TEST_METHOD::(std::stop_token stop) (lambda at 476)` | — | [483](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/provisioning_test/private/preparation_test.cpp#L483) | [477](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/provisioning_test/private/preparation_test.cpp#L477) | — | `(const prep::Error &error)` |

### tests/provisioning_test/private/staged_setup_test.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/provisioning_test/private/staged_setup_test.cpp) · provisioning_test (MSTest / fixture) · 2 catch, 2 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `tests::TEST_METHOD(RequiresExplicitInstallerGrantAndConfinesRealInstaller)` | — | [103](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/provisioning_test/private/staged_setup_test.cpp#L103) | [98](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/provisioning_test/private/staged_setup_test.cpp#L98) | — | `(const prep::Error &error)` |
| `tests::TEST_METHOD::(std::stop_token stop) (lambda at 142)` | — | [151](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/provisioning_test/private/staged_setup_test.cpp#L151) | [143](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/provisioning_test/private/staged_setup_test.cpp#L143) | — | `(const prep::Error &error)` |

### tests/provisioning_test/private/worker_support.hpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/provisioning_test/private/worker_support.hpp) · provisioning_test (MSTest / fixture) · 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `tests::fails_with(prep::Failure, Function)` | — | [44](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/provisioning_test/private/worker_support.hpp#L44) | [39](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/provisioning_test/private/worker_support.hpp#L39) | — | `(const prep::Error &error)` |

### tests/provisioning_worker_fixture/private/worker_entry.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/provisioning_worker_fixture/private/worker_entry.cpp) · provisioning_worker_fixture (MSTest / fixture) · 1 throw, 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `namespace_definition::managed_worker(fs::path, fs::path, wchar_t, wchar_t)` | [102](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/provisioning_worker_fixture/private/worker_entry.cpp#L102) | [93](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/provisioning_worker_fixture/private/worker_entry.cpp#L93) | [51](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/provisioning_worker_fixture/private/worker_entry.cpp#L51) | — | `(const dhp::Error &error)`, `rethrow` |

### tests/synthetic_engine_test/private/substitution_test.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/synthetic_engine_test/private/substitution_test.cpp) · synthetic_engine_test (MSTest / fixture) · 1 catch, 1 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `dh::conformance::TEST_METHOD(StrictCapabilityIsRejectedBeforeExecution)` | — | [254](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/synthetic_engine_test/private/substitution_test.cpp#L254) | [249](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/synthetic_engine_test/private/substitution_test.cpp#L249) | — | `(const std::invalid_argument &error)` |

### tests/ugs_test/private/distribution_test.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/ugs_test/private/distribution_test.cpp) · ugs_test (MSTest / fixture) · 3 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `tests::namespace_definition::build(fs::path, fs::path, fs::path, std::string)` | [65](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/ugs_test/private/distribution_test.cpp#L65) | — | — | — | `std::logic_error` |
| `tests::TEST_METHOD::(std::string_view, const artifacts::ZipExport &, const artifacts::ArchiveVersion &, const fs::path &, const Checkpoint &checkpoint) -> std::string (lambda at 326)` | [330](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/ugs_test/private/distribution_test.cpp#L330) | — | — | — | `std::logic_error` |
| `tests::TEST_METHOD::lambda_expression (lambda at 335)` | [335](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/ugs_test/private/distribution_test.cpp#L335) | — | — | — | `std::runtime_error` |

### tests/unreal_test/private/adapter_test.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/unreal_test/private/adapter_test.cpp) · unreal_test (MSTest / fixture) · 1 throw, 5 catch, 5 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `tests::namespace_definition::verify_perforce_publication_revisions(std::filesystem::path, std::filesystem::path, std::filesystem::path, std::string, dh::artifacts::ZipExport, dh::artifacts::ArchiveVersion)` | [122](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/unreal_test/private/adapter_test.cpp#L122) | [88](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/unreal_test/private/adapter_test.cpp#L88), [119](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/unreal_test/private/adapter_test.cpp#L119) | [72](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/unreal_test/private/adapter_test.cpp#L72), [84](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/unreal_test/private/adapter_test.cpp#L84) | — | `(const std::runtime_error &error)`, `rethrow` |
| `tests::TEST_METHOD(PerforceArchivePublicationCommitsAndReusesRealServerRevisions)` | — | [185](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/unreal_test/private/adapter_test.cpp#L185) | [181](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/unreal_test/private/adapter_test.cpp#L181) | — | `(const std::runtime_error &error)` |
| `tests::TEST_METHOD(RejectsBootForExactShippingVariant)` | — | [533](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/unreal_test/private/adapter_test.cpp#L533) | [528](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/unreal_test/private/adapter_test.cpp#L528) | — | `(const std::invalid_argument &error)` |
| `tests::TEST_METHOD(RejectsSelectedClientAndServerBeforeDiscovery)` | — | [556](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/unreal_test/private/adapter_test.cpp#L556) | [551](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/unreal_test/private/adapter_test.cpp#L551) | — | `(const std::invalid_argument &error)` |

### tests/workflow_test/private/environment_requirements_test.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/workflow_test/private/environment_requirements_test.cpp) · workflow_test (MSTest / fixture) · 1 throw

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `tests::TEST_METHOD::lambda_expression::(const dh::EnvironmentPlan &) (lambda at 182)` | [182](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/workflow_test/private/environment_requirements_test.cpp#L182) | — | — | — | `std::runtime_error` |

### tests/workflow_test/private/planning_test.cpp

[Base source](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/workflow_test/private/planning_test.cpp) · workflow_test (MSTest / fixture) · 2 catch, 2 try

| Function or declaration | Throw / rethrow | Catch | Try | Noexcept | Exception operands / handler types |
| --- | --- | --- | --- | --- | --- |
| `tests::TEST_METHOD(FormatTwoReportsEveryKindFoundAtTheReference)` | — | [189](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/workflow_test/private/planning_test.cpp#L189) | [185](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/workflow_test/private/planning_test.cpp#L185) | — | `(const std::invalid_argument &error)` |
| `tests::TEST_METHOD(MissingLaterCapabilityPreventsAnyOperation)` | — | [315](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/workflow_test/private/planning_test.cpp#L315) | [307](https://github.com/ocarizr/dark-hephy/blob/31888fa394cc47081353c59fd0efc2dcc01852e9/tests/workflow_test/private/planning_test.cpp#L307) | — | `(const std::invalid_argument &error)` |
