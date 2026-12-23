# CPP-01 migration inventory

Audit base `474cb7ae634fb41d8a4be06b3fe7c1c9dcd99246` (QA-03, PR #100). Paths are repository-relative and sorted by current path within each section. The owner is the project or purpose named in the heading. Current paths refer to the audit base. The other columns are proposals. See the [conventions and verification procedure](naming-and-includes.md).

| Base area | Tracked | Retained through CPP-04 | CPP-02 moves | CPP-03 production or CPP-04 test/tool moves |
| --- | ---: | ---: | ---: | ---: |
| `(root)` | 11 | 11 | 0 | 0 |
| `.github` | 3 | 3 | 0 | 0 |
| `build` | 56 | 56 | 0 | 0 |
| `docs` | 39 | 39 | 0 | 0 |
| `examples` | 33 | 33 | 0 | 0 |
| `fixtures` | 26 | 26 | 0 | 0 |
| `python` | 111 | 82 | 0 | 29 |
| `src` | 262 | 51 | 74 | 166 |
| `tests` | 49 | 5 | 0 | 44 |
| Total | 590 | 306 | 74 | 239 |

The 74 public headers include 29 that also move in CPP-03; 284 distinct tracked paths move across the two stages and CPP-04. Recompute both stage and distinct totals when rebasing the inventory. CPP-06 retired the Source Proof export, leaving 73 active public headers. CPP-08's new `src/result/public/result.hpp` is outside this base inventory.

## Public headers

Columns list the physical path and canonical logical include at each stage. Existing quote and angle spellings use the same current logical key. CPP-02 adopts the intermediate key for all exports; CPP-03 switches the rows whose final path differs. Surround logical includes with angle brackets in source.

### `application`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/application/public/darkhephy/application/application.hpp`<br>`darkhephy/application/application.hpp` | `src/application/public/application.hpp`<br>`application/application.hpp` | `src/application/public/workflow_use_cases.hpp`<br>`application/workflow_use_cases.hpp` | Identify the workflow use cases export. |
| `src/application/public/darkhephy/application/application_commands.hpp`<br>`darkhephy/application/application_commands.hpp` | `src/application/public/application_commands.hpp`<br>`application/application_commands.hpp` | `src/application/public/command_ports.hpp`<br>`application/command_ports.hpp` | Identify the command ports export. |
| `src/application/public/darkhephy/application/publication_planning.hpp`<br>`darkhephy/application/publication_planning.hpp` | `src/application/public/publication_planning.hpp`<br>`application/publication_planning.hpp` | `src/application/public/publication_planning.hpp`<br>`application/publication_planning.hpp` | Flatten the export path and retain the contract name. |
| `src/application/public/darkhephy/application/publication_policy.hpp`<br>`darkhephy/application/publication_policy.hpp` | `src/application/public/publication_policy.hpp`<br>`application/publication_policy.hpp` | `src/application/public/publication_policy.hpp`<br>`application/publication_policy.hpp` | Flatten the export path and retain the contract name. |
| `src/application/public/darkhephy/application/secret_access.hpp`<br>`darkhephy/application/secret_access.hpp` | `src/application/public/secret_access.hpp`<br>`application/secret_access.hpp` | `src/application/public/secret_access.hpp`<br>`application/secret_access.hpp` | Flatten the export path and retain the contract name. |

### `artifacts`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/artifacts/public/darkhephy/artifacts/archive_replay.hpp`<br>`darkhephy/artifacts/archive_replay.hpp` | `src/artifacts/public/archive_replay.hpp`<br>`artifacts/archive_replay.hpp` | `src/artifacts/public/archive_replay.hpp`<br>`artifacts/archive_replay.hpp` | Flatten the export path and retain the contract name. |
| `src/artifacts/public/darkhephy/artifacts/artifact_file_evidence.hpp`<br>`darkhephy/artifacts/artifact_file_evidence.hpp` | `src/artifacts/public/artifact_file_evidence.hpp`<br>`artifacts/artifact_file_evidence.hpp` | `src/artifacts/public/models/file_evidence.hpp`<br>`artifacts/models/file_evidence.hpp` | Identify the file evidence export. |
| `src/artifacts/public/darkhephy/artifacts/artifact_options.hpp`<br>`darkhephy/artifacts/artifact_options.hpp` | `src/artifacts/public/artifact_options.hpp`<br>`artifacts/artifact_options.hpp` | `src/artifacts/public/models/publication_options.hpp`<br>`artifacts/models/publication_options.hpp` | Identify the publication options export. |
| `src/artifacts/public/darkhephy/artifacts/artifact_products.hpp`<br>`darkhephy/artifacts/artifact_products.hpp` | `src/artifacts/public/artifact_products.hpp`<br>`artifacts/artifact_products.hpp` | `src/artifacts/public/models/products.hpp`<br>`artifacts/models/products.hpp` | Identify the products export. |
| `src/artifacts/public/darkhephy/artifacts/artifacts.hpp`<br>`darkhephy/artifacts/artifacts.hpp` | `src/artifacts/public/artifacts.hpp`<br>`artifacts/artifacts.hpp` | `src/artifacts/public/publication_compatibility.hpp`<br>`artifacts/publication_compatibility.hpp` | Identify the publication compatibility export. |
| `src/artifacts/public/darkhephy/artifacts/contracts/file_readback.hpp`<br>`darkhephy/artifacts/contracts/file_readback.hpp` | `src/artifacts/public/contracts/file_readback.hpp`<br>`artifacts/contracts/file_readback.hpp` | `src/artifacts/public/contracts/file_readback.hpp`<br>`artifacts/contracts/file_readback.hpp` | Flatten the export path and retain the contract name. |
| `src/artifacts/public/darkhephy/artifacts/contracts/http_publication.hpp`<br>`darkhephy/artifacts/contracts/http_publication.hpp` | `src/artifacts/public/contracts/http_publication.hpp`<br>`artifacts/contracts/http_publication.hpp` | `src/artifacts/public/contracts/http_publication.hpp`<br>`artifacts/contracts/http_publication.hpp` | Flatten the export path and retain the contract name. |
| `src/artifacts/public/darkhephy/artifacts/contracts/package_options.hpp`<br>`darkhephy/artifacts/contracts/package_options.hpp` | `src/artifacts/public/contracts/package_options.hpp`<br>`artifacts/contracts/package_options.hpp` | `src/artifacts/public/contracts/package_options.hpp`<br>`artifacts/contracts/package_options.hpp` | Flatten the export path and retain the contract name. |
| `src/artifacts/public/darkhephy/artifacts/contracts/publication_receipts.hpp`<br>`darkhephy/artifacts/contracts/publication_receipts.hpp` | `src/artifacts/public/contracts/publication_receipts.hpp`<br>`artifacts/contracts/publication_receipts.hpp` | `src/artifacts/public/contracts/publication_receipts.hpp`<br>`artifacts/contracts/publication_receipts.hpp` | Flatten the export path and retain the contract name. |
| `src/artifacts/public/darkhephy/artifacts/publication_provider.hpp`<br>`darkhephy/artifacts/publication_provider.hpp` | `src/artifacts/public/publication_provider.hpp`<br>`artifacts/publication_provider.hpp` | `src/artifacts/public/publication_provider.hpp`<br>`artifacts/publication_provider.hpp` | Flatten the export path and retain the contract name. |
| `src/artifacts/public/darkhephy/artifacts/verified_archive.hpp`<br>`darkhephy/artifacts/verified_archive.hpp` | `src/artifacts/public/verified_archive.hpp`<br>`artifacts/verified_archive.hpp` | `src/artifacts/public/verified_archive.hpp`<br>`artifacts/verified_archive.hpp` | Flatten the export path and retain the contract name. |
| `src/artifacts/public/darkhephy/artifacts/verified_product.hpp`<br>`darkhephy/artifacts/verified_product.hpp` | `src/artifacts/public/verified_product.hpp`<br>`artifacts/verified_product.hpp` | `src/artifacts/public/verified_product.hpp`<br>`artifacts/verified_product.hpp` | Flatten the export path and retain the contract name. |

### `build_specification`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/build_specification/public/darkhephy/build_specification/build.hpp`<br>`darkhephy/build_specification/build.hpp` | `src/build_specification/public/build.hpp`<br>`build_specification/build.hpp` | `src/build_specification/public/specification.hpp`<br>`build_specification/specification.hpp` | Identify the specification export. |
| `src/build_specification/public/darkhephy/build_specification/legacy/build.hpp`<br>`darkhephy/build_specification/legacy/build.hpp` | `src/build_specification/public/legacy/build.hpp`<br>`build_specification/legacy/build.hpp` | `src/build_specification/public/legacy/build.hpp`<br>`build_specification/legacy/build.hpp` | Preserve the compatibility entry point. |

### `cli`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/cli/public/darkhephy/cli/command_line.hpp`<br>`darkhephy/cli/command_line.hpp` | `src/cli/public/command_line.hpp`<br>`cli/command_line.hpp` | `src/cli/public/command_line.hpp`<br>`cli/command_line.hpp` | Flatten the export path and retain the contract name. |

### `content_policy`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/content_policy/public/darkhephy/content_policy/content_policy.hpp`<br>`darkhephy/content_policy/content_policy.hpp` | `src/content_policy/public/content_policy.hpp`<br>`content_policy/content_policy.hpp` | `src/content_policy/public/evaluation.hpp`<br>`content_policy/evaluation.hpp` | Identify the evaluation export. |
| `src/content_policy/public/darkhephy/content_policy/content_policy_definition.hpp`<br>`darkhephy/content_policy/content_policy_definition.hpp` | `src/content_policy/public/content_policy_definition.hpp`<br>`content_policy/content_policy_definition.hpp` | `src/content_policy/public/definition.hpp`<br>`content_policy/definition.hpp` | Identify the definition export. |
| `src/content_policy/public/darkhephy/content_policy/contracts/policy.hpp`<br>`darkhephy/content_policy/contracts/policy.hpp` | `src/content_policy/public/contracts/policy.hpp`<br>`content_policy/contracts/policy.hpp` | `src/content_policy/public/contracts/policy.hpp`<br>`content_policy/contracts/policy.hpp` | Flatten the export path and retain the contract name. |

### `directory`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/directory/public/darkhephy/directory/directory_provider.hpp`<br>`darkhephy/directory/directory_provider.hpp` | `src/directory/public/directory_provider.hpp`<br>`directory/directory_provider.hpp` | `src/directory/public/provider.hpp`<br>`directory/provider.hpp` | Identify the provider export. |

### `engine_contracts`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/engine_contracts/public/darkhephy/engine_contracts/binding.hpp`<br>`darkhephy/engine_contracts/binding.hpp` | `src/engine_contracts/public/binding.hpp`<br>`engine_contracts/binding.hpp` | `src/engine_contracts/public/binding.hpp`<br>`engine_contracts/binding.hpp` | Flatten the export path and retain the contract name. |
| `src/engine_contracts/public/darkhephy/engine_contracts/engine.hpp`<br>`darkhephy/engine_contracts/engine.hpp` | `src/engine_contracts/public/engine.hpp`<br>`engine_contracts/engine.hpp` | `src/engine_contracts/public/adapter.hpp`<br>`engine_contracts/adapter.hpp` | Identify the adapter export. |

### `environment`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/environment/public/darkhephy/environment/contracts/identity.hpp`<br>`darkhephy/environment/contracts/identity.hpp` | `src/environment/public/contracts/identity.hpp`<br>`environment/contracts/identity.hpp` | `src/environment/public/contracts/identity.hpp`<br>`environment/contracts/identity.hpp` | Flatten the export path and retain the contract name. |
| `src/environment/public/darkhephy/environment/contracts/observation.hpp`<br>`darkhephy/environment/contracts/observation.hpp` | `src/environment/public/contracts/observation.hpp`<br>`environment/contracts/observation.hpp` | `src/environment/public/contracts/observation.hpp`<br>`environment/contracts/observation.hpp` | Flatten the export path and retain the contract name. |
| `src/environment/public/darkhephy/environment/dependency_inspection.hpp`<br>`darkhephy/environment/dependency_inspection.hpp` | `src/environment/public/dependency_inspection.hpp`<br>`environment/dependency_inspection.hpp` | `src/environment/public/dependency_inspection.hpp`<br>`environment/dependency_inspection.hpp` | Flatten the export path and retain the contract name. |
| `src/environment/public/darkhephy/environment/environment.hpp`<br>`darkhephy/environment/environment.hpp` | `src/environment/public/environment.hpp`<br>`environment/environment.hpp` | `src/environment/public/requirements_and_recipes.hpp`<br>`environment/requirements_and_recipes.hpp` | Identify the requirements and recipes export. |
| `src/environment/public/darkhephy/environment/environment_identity.hpp`<br>`darkhephy/environment/environment_identity.hpp` | `src/environment/public/environment_identity.hpp`<br>`environment/environment_identity.hpp` | `src/environment/public/recipe_identity.hpp`<br>`environment/recipe_identity.hpp` | Identify the recipe identity export. |

### `execution`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/execution/public/darkhephy/execution/execution.hpp`<br>`darkhephy/execution/execution.hpp` | `src/execution/public/execution.hpp`<br>`execution/execution.hpp` | `src/execution/public/step_execution.hpp`<br>`execution/step_execution.hpp` | Identify the step execution export. |

### `git`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/git/public/darkhephy/git/git_source.hpp`<br>`darkhephy/git/git_source.hpp` | `src/git/public/git_source.hpp`<br>`git/git_source.hpp` | `src/git/public/source.hpp`<br>`git/source.hpp` | Identify the source export. |

### `http`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/http/public/darkhephy/http/http_provider.hpp`<br>`darkhephy/http/http_provider.hpp` | `src/http/public/http_provider.hpp`<br>`http/http_provider.hpp` | `src/http/public/provider.hpp`<br>`http/provider.hpp` | Identify the provider export. |

### `language`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/language/public/darkhephy/language/definition.hpp`<br>`darkhephy/language/definition.hpp` | `src/language/public/definition.hpp`<br>`language/definition.hpp` | `src/language/public/definition.hpp`<br>`language/definition.hpp` | Flatten the export path and retain the contract name. |
| `src/language/public/darkhephy/language/language.hpp`<br>`darkhephy/language/language.hpp` | `src/language/public/language.hpp`<br>`language/language.hpp` | `src/language/public/definition_binding.hpp`<br>`language/definition_binding.hpp` | Identify the definition binding export. |

### `models`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/models/public/darkhephy/models/host_target.hpp`<br>`darkhephy/models/host_target.hpp` | `src/models/public/host_target.hpp`<br>`models/host_target.hpp` | `src/models/public/host_target.hpp`<br>`models/host_target.hpp` | Flatten the export path and retain the contract name. |
| `src/models/public/darkhephy/models/json.hpp`<br>`darkhephy/models/json.hpp` | `src/models/public/json.hpp`<br>`models/json.hpp` | `src/models/public/json.hpp`<br>`models/json.hpp` | Flatten the export path and retain the contract name. |
| `src/models/public/darkhephy/models/json_fields.hpp`<br>`darkhephy/models/json_fields.hpp` | `src/models/public/json_fields.hpp`<br>`models/json_fields.hpp` | `src/models/public/json_fields.hpp`<br>`models/json_fields.hpp` | Flatten the export path and retain the contract name. |
| `src/models/public/darkhephy/models/legacy/host_target.hpp`<br>`darkhephy/models/legacy/host_target.hpp` | `src/models/public/legacy/host_target.hpp`<br>`models/legacy/host_target.hpp` | `src/models/public/legacy/host_target.hpp`<br>`models/legacy/host_target.hpp` | Preserve the compatibility entry point. |
| `src/models/public/darkhephy/models/operation.hpp`<br>`darkhephy/models/operation.hpp` | `src/models/public/operation.hpp`<br>`models/operation.hpp` | `src/models/public/operation.hpp`<br>`models/operation.hpp` | Flatten the export path and retain the contract name. |
| `src/models/public/darkhephy/models/path_text.hpp`<br>`darkhephy/models/path_text.hpp` | `src/models/public/path_text.hpp`<br>`models/path_text.hpp` | `src/models/public/path_text.hpp`<br>`models/path_text.hpp` | Flatten the export path and retain the contract name. |
| `src/models/public/darkhephy/models/source_location.hpp`<br>`darkhephy/models/source_location.hpp` | `src/models/public/source_location.hpp`<br>`models/source_location.hpp` | `src/models/public/source_location.hpp`<br>`models/source_location.hpp` | Flatten the export path and retain the contract name. |
| `src/models/public/darkhephy/models/utf8.hpp`<br>`darkhephy/models/utf8.hpp` | `src/models/public/utf8.hpp`<br>`models/utf8.hpp` | `src/models/public/utf8.hpp`<br>`models/utf8.hpp` | Flatten the export path and retain the contract name. |
| `src/models/public/darkhephy/models/version.hpp`<br>`darkhephy/models/version.hpp` | `src/models/public/version.hpp`<br>`models/version.hpp` | `src/models/public/version.hpp`<br>`models/version.hpp` | Flatten the export path and retain the contract name. |

### `perforce`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/perforce/public/darkhephy/perforce/perforce_source.hpp`<br>`darkhephy/perforce/perforce_source.hpp` | `src/perforce/public/perforce_source.hpp`<br>`perforce/perforce_source.hpp` | `src/perforce/public/source.hpp`<br>`perforce/source.hpp` | Identify the source export. |

### `platform_contracts`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/platform_contracts/public/darkhephy/platform_contracts/bounded_metadata.hpp`<br>`darkhephy/platform_contracts/bounded_metadata.hpp` | `src/platform_contracts/public/bounded_metadata.hpp`<br>`platform_contracts/bounded_metadata.hpp` | `src/platform_contracts/public/bounded_metadata.hpp`<br>`platform_contracts/bounded_metadata.hpp` | Flatten the export path and retain the contract name. |
| `src/platform_contracts/public/darkhephy/platform_contracts/effects.hpp`<br>`darkhephy/platform_contracts/effects.hpp` | `src/platform_contracts/public/effects.hpp`<br>`platform_contracts/effects.hpp` | `src/platform_contracts/public/effects.hpp`<br>`platform_contracts/effects.hpp` | Flatten the export path and retain the contract name. |
| `src/platform_contracts/public/darkhephy/platform_contracts/files.hpp`<br>`darkhephy/platform_contracts/files.hpp` | `src/platform_contracts/public/files.hpp`<br>`platform_contracts/files.hpp` | `src/platform_contracts/public/files.hpp`<br>`platform_contracts/files.hpp` | Flatten the export path and retain the contract name. |
| `src/platform_contracts/public/darkhephy/platform_contracts/legacy/paths.hpp`<br>`darkhephy/platform_contracts/legacy/paths.hpp` | `src/platform_contracts/public/legacy/paths.hpp`<br>`platform_contracts/legacy/paths.hpp` | `src/platform_contracts/public/legacy/paths.hpp`<br>`platform_contracts/legacy/paths.hpp` | Preserve the compatibility entry point. |
| `src/platform_contracts/public/darkhephy/platform_contracts/network_logon.hpp`<br>`darkhephy/platform_contracts/network_logon.hpp` | `src/platform_contracts/public/network_logon.hpp`<br>`platform_contracts/network_logon.hpp` | `src/platform_contracts/public/network_logon.hpp`<br>`platform_contracts/network_logon.hpp` | Flatten the export path and retain the contract name. |
| `src/platform_contracts/public/darkhephy/platform_contracts/paths.hpp`<br>`darkhephy/platform_contracts/paths.hpp` | `src/platform_contracts/public/paths.hpp`<br>`platform_contracts/paths.hpp` | `src/platform_contracts/public/paths.hpp`<br>`platform_contracts/paths.hpp` | Flatten the export path and retain the contract name. |
| `src/platform_contracts/public/darkhephy/platform_contracts/process.hpp`<br>`darkhephy/platform_contracts/process.hpp` | `src/platform_contracts/public/process.hpp`<br>`platform_contracts/process.hpp` | `src/platform_contracts/public/process.hpp`<br>`platform_contracts/process.hpp` | Flatten the export path and retain the contract name. |
| `src/platform_contracts/public/darkhephy/platform_contracts/publication_paths.hpp`<br>`darkhephy/platform_contracts/publication_paths.hpp` | `src/platform_contracts/public/publication_paths.hpp`<br>`platform_contracts/publication_paths.hpp` | `src/platform_contracts/public/publication_paths.hpp`<br>`platform_contracts/publication_paths.hpp` | Flatten the export path and retain the contract name. |
| `src/platform_contracts/public/darkhephy/platform_contracts/windows_files.hpp`<br>`darkhephy/platform_contracts/windows_files.hpp` | `src/platform_contracts/public/windows_files.hpp`<br>`platform_contracts/windows_files.hpp` | `src/platform_contracts/public/windows_files.hpp`<br>`platform_contracts/windows_files.hpp` | Flatten the export path and retain the contract name. |
| `src/platform_contracts/public/darkhephy/platform_contracts/windows_observation.hpp`<br>`darkhephy/platform_contracts/windows_observation.hpp` | `src/platform_contracts/public/windows_observation.hpp`<br>`platform_contracts/windows_observation.hpp` | `src/platform_contracts/public/windows_observation.hpp`<br>`platform_contracts/windows_observation.hpp` | Flatten the export path and retain the contract name. |

### `provisioning`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/provisioning/public/darkhephy/provisioning/provisioning.hpp`<br>`darkhephy/provisioning/provisioning.hpp` | `src/provisioning/public/provisioning.hpp`<br>`provisioning/provisioning.hpp` | `src/provisioning/public/preparation.hpp`<br>`provisioning/preparation.hpp` | Identify the preparation export. |
| `src/provisioning/public/darkhephy/provisioning/provisioning_types.hpp`<br>`darkhephy/provisioning/provisioning_types.hpp` | `src/provisioning/public/provisioning_types.hpp`<br>`provisioning/provisioning_types.hpp` | `src/provisioning/public/dependency_specs.hpp`<br>`provisioning/dependency_specs.hpp` | Identify the dependency specs export. |

### `source_evidence`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/source_evidence/public/darkhephy/source_evidence/git_revision.hpp`<br>`darkhephy/source_evidence/git_revision.hpp` | `src/source_evidence/public/git_revision.hpp`<br>`source_evidence/git_revision.hpp` | `src/source_evidence/public/git_revision.hpp`<br>`source_evidence/git_revision.hpp` | Flatten the export path and retain the contract name. |
| `src/source_evidence/public/darkhephy/source_evidence/source_proof.hpp`<br>`darkhephy/source_evidence/source_proof.hpp` | `src/source_evidence/public/source_proof.hpp`<br>`source_evidence/source_proof.hpp` | Retired in CPP-06 | Formerly `src/source_evidence/public/proof.hpp` with the key `source_evidence/proof.hpp`. |
| `src/source_evidence/public/darkhephy/source_evidence/source_query.hpp`<br>`darkhephy/source_evidence/source_query.hpp` | `src/source_evidence/public/source_query.hpp`<br>`source_evidence/source_query.hpp` | `src/source_evidence/public/query.hpp`<br>`source_evidence/query.hpp` | Identify the query export. |
| `src/source_evidence/public/darkhephy/source_evidence/source_snapshot.hpp`<br>`darkhephy/source_evidence/source_snapshot.hpp` | `src/source_evidence/public/source_snapshot.hpp`<br>`source_evidence/source_snapshot.hpp` | `src/source_evidence/public/snapshot.hpp`<br>`source_evidence/snapshot.hpp` | Identify the snapshot export. |

### `syntax`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/syntax/public/darkhephy/syntax/ast.hpp`<br>`darkhephy/syntax/ast.hpp` | `src/syntax/public/ast.hpp`<br>`syntax/ast.hpp` | `src/syntax/public/ast.hpp`<br>`syntax/ast.hpp` | Flatten the export path and retain the contract name. |
| `src/syntax/public/darkhephy/syntax/entry.hpp`<br>`darkhephy/syntax/entry.hpp` | `src/syntax/public/entry.hpp`<br>`syntax/entry.hpp` | `src/syntax/public/entry.hpp`<br>`syntax/entry.hpp` | Flatten the export path and retain the contract name. |
| `src/syntax/public/darkhephy/syntax/grammar.hpp`<br>`darkhephy/syntax/grammar.hpp` | `src/syntax/public/grammar.hpp`<br>`syntax/grammar.hpp` | `src/syntax/public/grammar.hpp`<br>`syntax/grammar.hpp` | Flatten the export path and retain the contract name. |
| `src/syntax/public/darkhephy/syntax/lexer.hpp`<br>`darkhephy/syntax/lexer.hpp` | `src/syntax/public/lexer.hpp`<br>`syntax/lexer.hpp` | `src/syntax/public/lexer.hpp`<br>`syntax/lexer.hpp` | Flatten the export path and retain the contract name. |

### `ugs`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/ugs/public/darkhephy/ugs/config.hpp`<br>`darkhephy/ugs/config.hpp` | `src/ugs/public/config.hpp`<br>`ugs/config.hpp` | `src/ugs/public/config.hpp`<br>`ugs/config.hpp` | Flatten the export path and retain the contract name. |
| `src/ugs/public/darkhephy/ugs/distribution.hpp`<br>`darkhephy/ugs/distribution.hpp` | `src/ugs/public/distribution.hpp`<br>`ugs/distribution.hpp` | `src/ugs/public/distribution.hpp`<br>`ugs/distribution.hpp` | Flatten the export path and retain the contract name. |

### `unreal`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/unreal/public/darkhephy/unreal/unreal.hpp`<br>`darkhephy/unreal/unreal.hpp` | `src/unreal/public/unreal.hpp`<br>`unreal/unreal.hpp` | `src/unreal/public/adapter.hpp`<br>`unreal/adapter.hpp` | Identify the adapter export. |
| `src/unreal/public/darkhephy/unreal/unreal_environment.hpp`<br>`darkhephy/unreal/unreal_environment.hpp` | `src/unreal/public/unreal_environment.hpp`<br>`unreal/unreal_environment.hpp` | `src/unreal/public/environment.hpp`<br>`unreal/environment.hpp` | Identify the environment export. |
| `src/unreal/public/darkhephy/unreal/unreal_package.hpp`<br>`darkhephy/unreal/unreal_package.hpp` | `src/unreal/public/unreal_package.hpp`<br>`unreal/unreal_package.hpp` | `src/unreal/public/package_evidence.hpp`<br>`unreal/package_evidence.hpp` | Identify the package evidence export. |
| `src/unreal/public/darkhephy/unreal/unreal_targets.hpp`<br>`darkhephy/unreal/unreal_targets.hpp` | `src/unreal/public/unreal_targets.hpp`<br>`unreal/unreal_targets.hpp` | `src/unreal/public/targets.hpp`<br>`unreal/targets.hpp` | Identify the targets export. |
| `src/unreal/public/darkhephy/unreal/unreal_ugs.hpp`<br>`darkhephy/unreal/unreal_ugs.hpp` | `src/unreal/public/unreal_ugs.hpp`<br>`unreal/unreal_ugs.hpp` | `src/unreal/public/editor_bundle.hpp`<br>`unreal/editor_bundle.hpp` | Identify the editor bundle export. |

### `workflow`

| Current path and include | CPP-02 path and include | Final path and include | Reason |
| --- | --- | --- | --- |
| `src/workflow/public/darkhephy/workflow/workflow.hpp`<br>`darkhephy/workflow/workflow.hpp` | `src/workflow/public/workflow.hpp`<br>`workflow/workflow.hpp` | `src/workflow/public/planning.hpp`<br>`workflow/planning.hpp` | Identify the planning export. |

## Exports added after CPP-04

| Public path and include key | Owning change |
| --- | --- |
| `src/result/public/result.hpp`<br>`result/result.hpp` | [CPP-08 shared result contract](cpp-08-result-contract.md) |
| `src/result/public/throwing_boundary.hpp`<br>`result/throwing_boundary.hpp` | [CPP-09 compatibility handoff](cpp-09-core-results.md#dependency-boundaries-and-handoff) |

## Private production files in CPP-03

These paths retain their current names in CPP-02. Include the owning private header by its path relative to the private root, using quotes, such as `"manifest_encoding.hpp"`. The inventory keeps matched declaration and implementation stems where the file pair represents the same seam.

### `application`

| Current path | Final path | Reason |
| --- | --- | --- |
| `src/application/private/application.cpp` | `src/application/private/workflow_use_cases.cpp` | Identify the workflow use cases responsibility within its owner. |
| `src/application/private/application_cli_inputs.cpp` | `src/application/private/command_inputs.cpp` | Identify the command inputs responsibility within its owner. |
| `src/application/private/application_files.cpp` | `src/application/private/definition_files.cpp` | Identify the definition files responsibility within its owner. |

### `artifacts`

| Current path | Final path | Reason |
| --- | --- | --- |
| `src/artifacts/private/artifact_editor_archive.cpp` | `src/artifacts/private/editor_archive.cpp` | Identify the editor archive responsibility within its owner. |
| `src/artifacts/private/artifact_evidence.cpp` | `src/artifacts/private/identity_evidence.cpp` | Identify the identity evidence responsibility within its owner. |
| `src/artifacts/private/artifact_evidence.hpp` | `src/artifacts/private/identity_evidence.hpp` | Identify the identity evidence responsibility within its owner. |
| `src/artifacts/private/artifact_file_readback_posix.cpp` | `src/artifacts/private/file_readback_posix.cpp` | Identify the file readback POSIX responsibility within its owner. |
| `src/artifacts/private/artifact_file_readback_windows.cpp` | `src/artifacts/private/file_readback_windows.cpp` | Identify the file readback Windows responsibility within its owner. |
| `src/artifacts/private/artifact_manifest.cpp` | `src/artifacts/private/manifest_encoding.cpp` | Identify the manifest encoding responsibility within its owner. |
| `src/artifacts/private/artifact_manifest.hpp` | `src/artifacts/private/manifest_encoding.hpp` | Identify the manifest encoding responsibility within its owner. |
| `src/artifacts/private/artifact_manifest_validation.cpp` | `src/artifacts/private/manifest_validation.cpp` | Identify the manifest validation responsibility within its owner. |
| `src/artifacts/private/artifact_names.cpp` | `src/artifacts/private/product_names.cpp` | Identify the product names responsibility within its owner. |
| `src/artifacts/private/artifact_paths.cpp` | `src/artifacts/private/destination_paths.cpp` | Identify the destination paths responsibility within its owner. |
| `src/artifacts/private/artifact_products.cpp` | `src/artifacts/private/product_catalog.cpp` | Identify the product catalog responsibility within its owner. |
| `src/artifacts/private/artifact_publication.cpp` | `src/artifacts/private/publication.cpp` | Identify the publication responsibility within its owner. |
| `src/artifacts/private/artifact_publication_stage.hpp` | `src/artifacts/private/publication_stage.hpp` | Identify the publication stage responsibility within its owner. |
| `src/artifacts/private/artifact_receipts.cpp` | `src/artifacts/private/receipts.cpp` | Identify the receipts responsibility within its owner. |
| `src/artifacts/private/artifact_verified_product.cpp` | `src/artifacts/private/verified_product.cpp` | Identify the verified product responsibility within its owner. |
| `src/artifacts/private/artifact_zip_entry.cpp` | `src/artifacts/private/zip_entry.cpp` | Identify the ZIP entry responsibility within its owner. |
| `src/artifacts/private/artifact_zip_entry.hpp` | `src/artifacts/private/zip_entry.hpp` | Identify the ZIP entry responsibility within its owner. |
| `src/artifacts/private/artifact_zip_io.hpp` | `src/artifacts/private/zip_io.hpp` | Identify the ZIP io responsibility within its owner. |
| `src/artifacts/private/artifact_zip_posix.cpp` | `src/artifacts/private/zip_posix.cpp` | Identify the ZIP POSIX responsibility within its owner. |
| `src/artifacts/private/artifact_zip_records.cpp` | `src/artifacts/private/zip_records.cpp` | Identify the ZIP records responsibility within its owner. |
| `src/artifacts/private/artifact_zip_records.hpp` | `src/artifacts/private/zip_records.hpp` | Identify the ZIP records responsibility within its owner. |
| `src/artifacts/private/artifact_zip_verification.cpp` | `src/artifacts/private/zip_verification.cpp` | Identify the ZIP verification responsibility within its owner. |
| `src/artifacts/private/artifact_zip_windows.cpp` | `src/artifacts/private/zip_windows.cpp` | Identify the ZIP Windows responsibility within its owner. |
| `src/artifacts/private/artifact_zip_writer.cpp` | `src/artifacts/private/zip_writer.cpp` | Identify the ZIP writer responsibility within its owner. |
| `src/artifacts/private/artifacts.cpp` | `src/artifacts/private/inventory.cpp` | Identify the inventory responsibility within its owner. |

### `build_specification`

| Current path | Final path | Reason |
| --- | --- | --- |
| `src/build_specification/private/build.cpp` | `src/build_specification/private/specification.cpp` | Identify the specification responsibility within its owner. |

### `content_policy`

| Current path | Final path | Reason |
| --- | --- | --- |
| `src/content_policy/private/content_policy.cpp` | `src/content_policy/private/evaluation.cpp` | Identify the evaluation responsibility within its owner. |

### `darkhephy`

| Current path | Final path | Reason |
| --- | --- | --- |
| `src/darkhephy/private/main.cpp` | `src/darkhephy/private/startup.cpp` | Identify the startup responsibility within its owner. |

### `directory`

| Current path | Final path | Reason |
| --- | --- | --- |
| `src/directory/private/directory_provider_posix.cpp` | `src/directory/private/provider_posix.cpp` | Identify the provider POSIX responsibility within its owner. |
| `src/directory/private/directory_provider_windows.cpp` | `src/directory/private/provider_windows.cpp` | Identify the provider Windows responsibility within its owner. |
| `src/directory/private/directory_store_windows.cpp` | `src/directory/private/store_windows.cpp` | Identify the store Windows responsibility within its owner. |
| `src/directory/private/directory_store_windows.hpp` | `src/directory/private/store_windows.hpp` | Identify the store Windows responsibility within its owner. |

### `environment_contracts`

| Current path | Final path | Reason |
| --- | --- | --- |
| `src/environment_contracts/private/environment.cpp` | `src/environment_contracts/private/recipe_resolution.cpp` | Identify the recipe resolution responsibility within its owner. |

### `execution`

| Current path | Final path | Reason |
| --- | --- | --- |
| `src/execution/private/execution.cpp` | `src/execution/private/step_execution.cpp` | Identify the step execution responsibility within its owner. |

### `git`

| Current path | Final path | Reason |
| --- | --- | --- |
| `src/git/private/git_metadata.cpp` | `src/git/private/repository_metadata.cpp` | Identify the repository metadata responsibility within its owner. |
| `src/git/private/git_metadata.hpp` | `src/git/private/repository_metadata.hpp` | Identify the repository metadata responsibility within its owner. |
| `src/git/private/git_workspace.cpp` | `src/git/private/workspace.cpp` | Identify the workspace responsibility within its owner. |

### `http`

| Current path | Final path | Reason |
| --- | --- | --- |
| `src/http/private/http_provider_posix.cpp` | `src/http/private/provider_posix.cpp` | Identify the provider POSIX responsibility within its owner. |
| `src/http/private/http_provider_windows.cpp` | `src/http/private/provider_windows.cpp` | Identify the provider Windows responsibility within its owner. |
| `src/http/private/http_transfer_windows.cpp` | `src/http/private/transfer_windows.cpp` | Identify the transfer Windows responsibility within its owner. |
| `src/http/private/http_transfer_windows.hpp` | `src/http/private/transfer_windows.hpp` | Identify the transfer Windows responsibility within its owner. |

### `language`

| Current path | Final path | Reason |
| --- | --- | --- |
| `src/language/private/language.cpp` | `src/language/private/definition_binding.cpp` | Identify the definition binding responsibility within its owner. |
| `src/language/private/language_binding.hpp` | `src/language/private/binding_context.hpp` | Identify the binding context responsibility within its owner. |
| `src/language/private/language_entry.cpp` | `src/language/private/entry_binding.cpp` | Identify the entry binding responsibility within its owner. |
| `src/language/private/language_entry.hpp` | `src/language/private/entry_binding.hpp` | Identify the entry binding responsibility within its owner. |
| `src/language/private/language_entry_projection.hpp` | `src/language/private/entry_projection.hpp` | Identify the entry projection responsibility within its owner. |
| `src/language/private/language_entry_resources.cpp` | `src/language/private/entry_resources.cpp` | Identify the entry resources responsibility within its owner. |
| `src/language/private/language_entry_steps.cpp` | `src/language/private/entry_steps.cpp` | Identify the entry steps responsibility within its owner. |
| `src/language/private/language_fields.cpp` | `src/language/private/field_reads.cpp` | Identify the field reads responsibility within its owner. |
| `src/language/private/language_inputs.cpp` | `src/language/private/inputs.cpp` | Identify the inputs responsibility within its owner. |
| `src/language/private/language_inputs.hpp` | `src/language/private/inputs.hpp` | Identify the inputs responsibility within its owner. |
| `src/language/private/language_interpolation.cpp` | `src/language/private/interpolation.cpp` | Identify the interpolation responsibility within its owner. |
| `src/language/private/language_modules.cpp` | `src/language/private/modules.cpp` | Identify the modules responsibility within its owner. |
| `src/language/private/language_profile.cpp` | `src/language/private/profile.cpp` | Identify the profile responsibility within its owner. |
| `src/language/private/language_resources.cpp` | `src/language/private/resources.cpp` | Identify the resources responsibility within its owner. |
| `src/language/private/language_scope.cpp` | `src/language/private/scope.cpp` | Identify the scope responsibility within its owner. |
| `src/language/private/language_types.cpp` | `src/language/private/types.cpp` | Identify the types responsibility within its owner. |
| `src/language/private/language_types.hpp` | `src/language/private/types.hpp` | Identify the types responsibility within its owner. |

### `perforce`

| Current path | Final path | Reason |
| --- | --- | --- |
| `src/perforce/private/perforce_archive.cpp` | `src/perforce/private/archive_publication.cpp` | Identify the archive publication responsibility within its owner. |
| `src/perforce/private/perforce_archive_windows.cpp` | `src/perforce/private/archive_publication_windows.cpp` | Identify the archive publication Windows responsibility within its owner. |
| `src/perforce/private/perforce_binding.hpp` | `src/perforce/private/command_binding.hpp` | Identify the command binding responsibility within its owner. |
| `src/perforce/private/perforce_client.cpp` | `src/perforce/private/client.cpp` | Identify the client responsibility within its owner. |
| `src/perforce/private/perforce_client_windows.cpp` | `src/perforce/private/client_windows.cpp` | Identify the client Windows responsibility within its owner. |
| `src/perforce/private/perforce_detail.hpp` | `src/perforce/private/provider_detail.hpp` | Identify the provider detail responsibility within its owner. |
| `src/perforce/private/perforce_import_windows.cpp` | `src/perforce/private/engine_import_windows.cpp` | Identify the engine import Windows responsibility within its owner. |
| `src/perforce/private/perforce_posix.cpp` | `src/perforce/private/provider_posix.cpp` | Identify the provider POSIX responsibility within its owner. |
| `src/perforce/private/perforce_snapshot.cpp` | `src/perforce/private/snapshot.cpp` | Identify the snapshot responsibility within its owner. |
| `src/perforce/private/perforce_snapshot_windows.cpp` | `src/perforce/private/snapshot_windows.cpp` | Identify the snapshot Windows responsibility within its owner. |

### `platform_services`

| Current path | Final path | Reason |
| --- | --- | --- |
| `src/platform_services/private/common.cpp` | `src/platform_services/private/files_and_argument_quoting.cpp` | Identify the files and argument quoting responsibility within its owner. |

### `provisioning`

| Current path | Final path | Reason |
| --- | --- | --- |
| `src/provisioning/private/provisioning.cpp` | `src/provisioning/private/preparation_preview.cpp` | Identify the preparation preview responsibility within its owner. |
| `src/provisioning/private/provisioning_archive_windows.cpp` | `src/provisioning/private/archive_windows.cpp` | Identify the archive Windows responsibility within its owner. |
| `src/provisioning/private/provisioning_detail.hpp` | `src/provisioning/private/setup_internals.hpp` | Identify the setup internals responsibility within its owner. |
| `src/provisioning/private/provisioning_handoff.cpp` | `src/provisioning/private/handoff.cpp` | Identify the handoff responsibility within its owner. |
| `src/provisioning/private/provisioning_installer_windows.cpp` | `src/provisioning/private/installer_windows.cpp` | Identify the installer Windows responsibility within its owner. |
| `src/provisioning/private/provisioning_machine_inputs_windows.cpp` | `src/provisioning/private/machine_inputs_windows.cpp` | Identify the machine inputs Windows responsibility within its owner. |
| `src/provisioning/private/provisioning_machine_journal_windows.cpp` | `src/provisioning/private/machine_journal_windows.cpp` | Identify the machine journal Windows responsibility within its owner. |
| `src/provisioning/private/provisioning_machine_phase_windows.cpp` | `src/provisioning/private/machine_phase_windows.cpp` | Identify the machine phase Windows responsibility within its owner. |
| `src/provisioning/private/provisioning_machine_process_windows.cpp` | `src/provisioning/private/machine_process_windows.cpp` | Identify the machine process Windows responsibility within its owner. |
| `src/provisioning/private/provisioning_machine_security_windows.hpp` | `src/provisioning/private/machine_security_windows.hpp` | Identify the machine security Windows responsibility within its owner. |
| `src/provisioning/private/provisioning_payload_windows.cpp` | `src/provisioning/private/payload_windows.cpp` | Identify the payload Windows responsibility within its owner. |
| `src/provisioning/private/provisioning_posix.cpp` | `src/provisioning/private/setup_host_posix.cpp` | Identify the setup host POSIX responsibility within its owner. |
| `src/provisioning/private/provisioning_setup.cpp` | `src/provisioning/private/setup.cpp` | Identify the setup responsibility within its owner. |
| `src/provisioning/private/provisioning_windows.cpp` | `src/provisioning/private/setup_host_windows.cpp` | Identify the setup host Windows responsibility within its owner. |

### `unreal`

| Current path | Final path | Reason |
| --- | --- | --- |
| `src/unreal/private/unreal.cpp` | `src/unreal/private/tool_launch.cpp` | Identify the tool launch responsibility within its owner. |
| `src/unreal/private/unreal_build.cpp` | `src/unreal/private/build.cpp` | Identify the build responsibility within its owner. |
| `src/unreal/private/unreal_build_binding.cpp` | `src/unreal/private/build_binding.cpp` | Identify the build binding responsibility within its owner. |
| `src/unreal/private/unreal_build_evidence.cpp` | `src/unreal/private/build_evidence.cpp` | Identify the build evidence responsibility within its owner. |
| `src/unreal/private/unreal_build_evidence.hpp` | `src/unreal/private/build_evidence.hpp` | Identify the build evidence responsibility within its owner. |
| `src/unreal/private/unreal_build_report.cpp` | `src/unreal/private/build_report.cpp` | Identify the build report responsibility within its owner. |
| `src/unreal/private/unreal_commands.cpp` | `src/unreal/private/tool_commands.cpp` | Identify the tool commands responsibility within its owner. |
| `src/unreal/private/unreal_detail.hpp` | `src/unreal/private/adapter_internals.hpp` | Identify the adapter internals responsibility within its owner. |
| `src/unreal/private/unreal_discovery_detail.hpp` | `src/unreal/private/discovery_internals.hpp` | Identify the discovery internals responsibility within its owner. |
| `src/unreal/private/unreal_editor_bundle_windows.cpp` | `src/unreal/private/editor_bundle_windows.cpp` | Identify the editor bundle Windows responsibility within its owner. |
| `src/unreal/private/unreal_editor_evidence.cpp` | `src/unreal/private/editor_evidence.cpp` | Identify the editor evidence responsibility within its owner. |
| `src/unreal/private/unreal_engine_discovery.cpp` | `src/unreal/private/engine_discovery.cpp` | Identify the engine discovery responsibility within its owner. |
| `src/unreal/private/unreal_environment.cpp` | `src/unreal/private/environment.cpp` | Identify the environment responsibility within its owner. |
| `src/unreal/private/unreal_environment_windows.cpp` | `src/unreal/private/environment_windows.cpp` | Identify the environment Windows responsibility within its owner. |
| `src/unreal/private/unreal_host_posix.cpp` | `src/unreal/private/host_posix.cpp` | Identify the host POSIX responsibility within its owner. |
| `src/unreal/private/unreal_operations.cpp` | `src/unreal/private/operations.cpp` | Identify the operations responsibility within its owner. |
| `src/unreal/private/unreal_package.cpp` | `src/unreal/private/staged_package_listings.cpp` | Identify the staged package listings responsibility within its owner. |
| `src/unreal/private/unreal_package_inventory_windows.cpp` | `src/unreal/private/package_inventory_windows.cpp` | Identify the package inventory Windows responsibility within its owner. |
| `src/unreal/private/unreal_package_ordinary.cpp` | `src/unreal/private/ordinary_package.cpp` | Identify the ordinary package responsibility within its owner. |
| `src/unreal/private/unreal_package_product.hpp` | `src/unreal/private/package_product.hpp` | Identify the package product responsibility within its owner. |
| `src/unreal/private/unreal_package_project_windows.cpp` | `src/unreal/private/package_project_windows.cpp` | Identify the package project Windows responsibility within its owner. |
| `src/unreal/private/unreal_package_report_windows.cpp` | `src/unreal/private/package_report_windows.cpp` | Identify the package report Windows responsibility within its owner. |
| `src/unreal/private/unreal_package_source.cpp` | `src/unreal/private/source_package_expectations.cpp` | Identify the source package expectations responsibility within its owner. |
| `src/unreal/private/unreal_package_target_windows.cpp` | `src/unreal/private/package_target_windows.cpp` | Identify the package target Windows responsibility within its owner. |
| `src/unreal/private/unreal_package_tools_windows.cpp` | `src/unreal/private/package_tools_windows.cpp` | Identify the package tools Windows responsibility within its owner. |
| `src/unreal/private/unreal_package_windows.cpp` | `src/unreal/private/package_windows.cpp` | Identify the package Windows responsibility within its owner. |
| `src/unreal/private/unreal_packaging_discovery.hpp` | `src/unreal/private/packaging_discovery.hpp` | Identify the packaging discovery responsibility within its owner. |
| `src/unreal/private/unreal_packaging_discovery_windows.cpp` | `src/unreal/private/packaging_discovery_windows.cpp` | Identify the packaging discovery Windows responsibility within its owner. |
| `src/unreal/private/unreal_prerequisite_inspection_windows.cpp` | `src/unreal/private/prerequisite_inspection_windows.cpp` | Identify the prerequisite inspection Windows responsibility within its owner. |
| `src/unreal/private/unreal_probe.cpp` | `src/unreal/private/probe.cpp` | Identify the probe responsibility within its owner. |
| `src/unreal/private/unreal_project_discovery.cpp` | `src/unreal/private/project_discovery.cpp` | Identify the project discovery responsibility within its owner. |
| `src/unreal/private/unreal_reports.cpp` | `src/unreal/private/operation_reports.cpp` | Identify the operation reports responsibility within its owner. |
| `src/unreal/private/unreal_selected_package.hpp` | `src/unreal/private/selected_package.hpp` | Identify the selected package responsibility within its owner. |
| `src/unreal/private/unreal_source_setup.cpp` | `src/unreal/private/source_setup.cpp` | Identify the source setup responsibility within its owner. |
| `src/unreal/private/unreal_stock_targets.cpp` | `src/unreal/private/stock_targets.cpp` | Identify the stock targets responsibility within its owner. |
| `src/unreal/private/unreal_target_metadata.cpp` | `src/unreal/private/target_metadata.cpp` | Identify the target metadata responsibility within its owner. |
| `src/unreal/private/unreal_target_metadata.hpp` | `src/unreal/private/target_metadata.hpp` | Identify the target metadata responsibility within its owner. |
| `src/unreal/private/unreal_targets.cpp` | `src/unreal/private/targets.cpp` | Identify the targets responsibility within its owner. |
| `src/unreal/private/unreal_ugs_editor.hpp` | `src/unreal/private/ugs_editor.hpp` | Identify the UGS editor responsibility within its owner. |
| `src/unreal/private/unreal_ugs_editor_build_windows.cpp` | `src/unreal/private/ugs_editor_build_windows.cpp` | Identify the UGS editor build Windows responsibility within its owner. |
| `src/unreal/private/unreal_ugs_tools_windows.cpp` | `src/unreal/private/ugs_tools_windows.cpp` | Identify the UGS tools Windows responsibility within its owner. |
| `src/unreal/private/unreal_windows_prerequisites.hpp` | `src/unreal/private/windows_prerequisites.hpp` | Identify the Windows prerequisites responsibility within its owner. |

### `workflow`

| Current path | Final path | Reason |
| --- | --- | --- |
| `src/workflow/private/workflow.cpp` | `src/workflow/private/planning.cpp` | Identify the planning responsibility within its owner. |
| `src/workflow/private/workflow_capabilities.cpp` | `src/workflow/private/capabilities.cpp` | Identify the capabilities responsibility within its owner. |
| `src/workflow/private/workflow_detail.hpp` | `src/workflow/private/planning_context.hpp` | Identify the planning context responsibility within its owner. |
| `src/workflow/private/workflow_eligibility.cpp` | `src/workflow/private/eligibility.cpp` | Identify the eligibility responsibility within its owner. |
| `src/workflow/private/workflow_environment.cpp` | `src/workflow/private/environment_requirements.cpp` | Identify the environment requirements responsibility within its owner. |
| `src/workflow/private/workflow_identity.cpp` | `src/workflow/private/plan_identity.cpp` | Identify the plan identity responsibility within its owner. |
| `src/workflow/private/workflow_ordering.cpp` | `src/workflow/private/step_ordering.cpp` | Identify the step ordering responsibility within its owner. |
| `src/workflow/private/workflow_package.cpp` | `src/workflow/private/package_binding.cpp` | Identify the package binding responsibility within its owner. |
| `src/workflow/private/workflow_step.cpp` | `src/workflow/private/step_resolution.cpp` | Identify the step resolution responsibility within its owner. |

## Native tests and Python in CPP-04

Keep the project and Python purpose directories from LAYOUT-01. Preserve MSTest test classes, methods, fixture outputs and suite project names; preserve pytest `test_` discovery and test functions. Compare case and prerequisite coverage when file-derived node IDs change.

### `build`

| Current path | Final path | Reason |
| --- | --- | --- |
| `python/build/build_parity.py` | `python/build/native_parity.py` | Identify the native parity responsibility within its owner. |

### `engineering`

| Current path | Final path | Reason |
| --- | --- | --- |
| `python/engineering/engineering_architecture.py` | `python/engineering/architecture.py` | Identify the architecture responsibility within its owner. |
| `python/engineering/engineering_baseline.json` | `python/engineering/baseline.json` | Identify the baseline responsibility within its owner. |
| `python/engineering/engineering_debt.py` | `python/engineering/debt.py` | Identify the debt responsibility within its owner. |
| `python/engineering/engineering_exceptions.json` | `python/engineering/exceptions.json` | Identify the exceptions responsibility within its owner. |
| `python/engineering/engineering_matrix.json` | `python/engineering/ownership_matrix.json` | Identify the ownership matrix responsibility within its owner. |
| `python/engineering/engineering_metrics.py` | `python/engineering/metrics.py` | Identify the metrics responsibility within its owner. |
| `python/engineering/engineering_native.py` | `python/engineering/native_analysis.py` | Identify the native analysis responsibility within its owner. |
| `python/engineering/engineering_policy.py` | `python/engineering/policy.py` | Identify the policy responsibility within its owner. |
| `python/engineering/engineering_powershell.ps1` | `python/engineering/analyze_powershell.ps1` | Identify the analyze powershell responsibility within its owner. |
| `python/engineering/engineering_powershell.py` | `python/engineering/powershell_analysis.py` | Identify the powershell analysis responsibility within its owner. |
| `python/engineering/requirements-engineering.txt` | `python/engineering/requirements.txt` | Use the task directory to identify the dependency set. |

### `formatting`

| Current path | Final path | Reason |
| --- | --- | --- |
| `python/formatting/requirements-format.txt` | `python/formatting/requirements.txt` | Use the task directory to identify the dependency set. |

### `qualification`

| Current path | Final path | Reason |
| --- | --- | --- |
| `python/qualification/artifacts/artifact_qualification.py` | `python/qualification/artifacts/qualify_publication.py` | Identify the qualify publication responsibility within its owner. |
| `python/qualification/artifacts/artifact_qualification_service.py` | `python/qualification/artifacts/qualification_service.py` | Identify the qualification service responsibility within its owner. |
| `python/qualification/artifacts/artifact_qualification_worker.py` | `python/qualification/artifacts/directory_worker.py` | Identify the directory worker responsibility within its owner. |
| `python/qualification/unreal/unreal_package_evidence.py` | `python/qualification/unreal/package_evidence.py` | Identify the package evidence responsibility within its owner. |
| `python/qualification/unreal/unreal_package_fixture.py` | `python/qualification/unreal/package_fixture.py` | Identify the package fixture responsibility within its owner. |
| `python/qualification/unreal/unreal_qualification_fixture.py` | `python/qualification/unreal/qualification_fixture.py` | Identify the qualification fixture responsibility within its owner. |

### `release`

| Current path | Final path | Reason |
| --- | --- | --- |
| `python/release/release_version.py` | `python/release/classify_version.py` | Identify the classify version responsibility within its owner. |

### `testing`

| Current path | Final path | Reason |
| --- | --- | --- |
| `python/testing/requirements-test.txt` | `python/testing/requirements.txt` | Use the task directory to identify the dependency set. |

### `tests`

| Current path | Final path | Reason |
| --- | --- | --- |
| `python/tests/cli_support/cli_environment_fixtures.py` | `python/tests/cli_support/environment_fixtures.py` | Identify the environment fixtures responsibility within its owner. |
| `python/tests/cli_support/cli_fixtures.py` | `python/tests/cli_support/fixtures.py` | Identify the fixtures responsibility within its owner. |
| `python/tests/cli_support/cli_unreal_fixtures.py` | `python/tests/cli_support/unreal_fixtures.py` | Identify the unreal fixtures responsibility within its owner. |
| `python/tests/unreal_qualification_checks/unreal_launcher_builds.py` | `python/tests/unreal_qualification_checks/launcher_builds.py` | Identify the launcher builds responsibility within its owner. |
| `python/tests/unreal_qualification_checks/unreal_native_fixtures.py` | `python/tests/unreal_qualification_checks/native_fixtures.py` | Identify the native fixtures responsibility within its owner. |
| `python/tests/unreal_qualification_checks/unreal_source_evidence.py` | `python/tests/unreal_qualification_checks/source_evidence.py` | Identify the source evidence responsibility within its owner. |
| `python/tests/unreal_qualification_checks/unreal_strict_evidence.py` | `python/tests/unreal_qualification_checks/strict_evidence.py` | Identify the strict evidence responsibility within its owner. |

### `worker`

| Current path | Final path | Reason |
| --- | --- | --- |
| `python/worker/requirements-secret-worker.txt` | `python/worker/requirements.txt` | Use the task directory to identify the dependency set. |

### `application_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/application_test/private/application_test.cpp` | `tests/application_test/private/workflow_use_cases_test.cpp` | Identify the workflow use cases coverage or fixture. |

### `artifacts_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/artifacts_test/private/artifact_fixture.hpp` | `tests/artifacts_test/support/archive_fixture.hpp` | Declare the archive fixture as shared test support. |
| `tests/artifacts_test/private/artifact_product_test.cpp` | `tests/artifacts_test/private/product_test.cpp` | Identify the product coverage or fixture. |
| `tests/artifacts_test/private/artifact_publication_policy_test.cpp` | `tests/artifacts_test/private/publication_policy_test.cpp` | Identify the publication policy coverage or fixture. |
| `tests/artifacts_test/private/artifact_zip_test.cpp` | `tests/artifacts_test/private/zip_test.cpp` | Identify the ZIP coverage or fixture. |

### `build_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/build_test/private/build_test.cpp` | `tests/build_test/private/specification_test.cpp` | Identify the specification coverage or fixture. |

### `cli_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/cli_test/private/cli_test.cpp` | `tests/cli_test/private/command_line_test.cpp` | Identify the command line coverage or fixture. |

### `content_policy_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/content_policy_test/private/content_policy_test.cpp` | `tests/content_policy_test/private/evaluation_test.cpp` | Identify the evaluation coverage or fixture. |

### `directory_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/directory_test/private/artifact_directory_test.cpp` | `tests/directory_test/private/publication_test.cpp` | Identify the publication coverage or fixture. |
| `tests/directory_test/private/directory_fixture.hpp` | `tests/directory_test/private/publication_fixture.hpp` | Identify the publication fixture coverage or fixture. |
| `tests/directory_test/private/directory_logon_test_windows.cpp` | `tests/directory_test/private/network_logon_test_windows.cpp` | Identify the network logon Windows coverage or fixture. |
| `tests/directory_test/private/directory_worker_test_windows.cpp` | `tests/directory_test/private/worker_delivery_test_windows.cpp` | Identify the worker delivery Windows coverage or fixture. |

### `engine_contracts_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/engine_contracts_test/private/engine_contracts_test.cpp` | `tests/engine_contracts_test/private/capabilities_test.cpp` | Identify the capabilities coverage or fixture. |

### `environment_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/environment_test/private/environment_test.cpp` | `tests/environment_test/private/readiness_test.cpp` | Identify the readiness coverage or fixture. |

### `execution_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/execution_test/private/execution_test.cpp` | `tests/execution_test/private/step_execution_test.cpp` | Identify the step execution coverage or fixture. |

### `git_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/git_test/private/git_test.cpp` | `tests/git_test/private/workspace_test.cpp` | Identify the workspace coverage or fixture. |

### `http_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/http_test/private/http_delivery_test.cpp` | `tests/http_test/private/delivery_test.cpp` | Identify the delivery coverage or fixture. |

### `language_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/language_test/private/language_test.cpp` | `tests/language_test/private/definition_binding_test.cpp` | Identify the definition binding coverage or fixture. |

### `perforce_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/perforce_test/private/perforce_test.cpp` | `tests/perforce_test/private/source_and_publication_test.cpp` | Identify the source and publication coverage or fixture. |

### `platform_fixture`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/platform_fixture/private/platform_fixture.cpp` | `tests/platform_fixture/private/host_probe.cpp` | Identify the host probe coverage or fixture. |

### `platform_services_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/platform_services_test/private/platform_services_test.cpp` | `tests/platform_services_test/private/host_services_test.cpp` | Identify the host services coverage or fixture. |

### `provisioning_fixture`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/provisioning_fixture/private/provisioning_fixture.cpp` | `tests/provisioning_fixture/private/installer_fixture.cpp` | Identify the installer fixture coverage or fixture. |
| `tests/provisioning_fixture/private/provisioning_fixture_host.hpp` | `tests/provisioning_fixture/private/installer_host.hpp` | Identify the installer host coverage or fixture. |
| `tests/provisioning_fixture/private/provisioning_fixture_host_windows.cpp` | `tests/provisioning_fixture/private/installer_host_windows.cpp` | Identify the installer host Windows coverage or fixture. |

### `provisioning_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/provisioning_test/private/provisioning_fixture_process.hpp` | `tests/provisioning_test/private/fixture_process.hpp` | Identify the fixture process coverage or fixture. |
| `tests/provisioning_test/private/provisioning_fixture_windows.cpp` | `tests/provisioning_test/private/fixture_process_windows.cpp` | Identify the fixture process Windows coverage or fixture. |
| `tests/provisioning_test/private/provisioning_managed_support.hpp` | `tests/provisioning_test/private/managed_support.hpp` | Identify the managed support coverage or fixture. |
| `tests/provisioning_test/private/provisioning_managed_test.cpp` | `tests/provisioning_test/private/managed_install_test.cpp` | Identify the managed install coverage or fixture. |
| `tests/provisioning_test/private/provisioning_staged_test.cpp` | `tests/provisioning_test/private/staged_setup_test.cpp` | Identify the staged setup coverage or fixture. |
| `tests/provisioning_test/private/provisioning_test.cpp` | `tests/provisioning_test/private/preparation_test.cpp` | Identify the preparation coverage or fixture. |
| `tests/provisioning_test/private/provisioning_worker_support.hpp` | `tests/provisioning_test/private/worker_support.hpp` | Identify the worker support coverage or fixture. |

### `provisioning_worker_fixture`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/provisioning_worker_fixture/private/provisioning_worker_fixture.cpp` | `tests/provisioning_worker_fixture/private/worker_entry.cpp` | Identify the worker entry coverage or fixture. |

### `syntax_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/syntax_test/private/syntax_test.cpp` | `tests/syntax_test/private/entry_syntax_test.cpp` | Identify the entry syntax coverage or fixture. |

### `synthetic_engine_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/synthetic_engine_test/private/synthetic_engine_test.cpp` | `tests/synthetic_engine_test/private/substitution_test.cpp` | Identify the substitution coverage or fixture. |

### `ugs_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/ugs_test/private/ugs_config_test.cpp` | `tests/ugs_test/private/config_test.cpp` | Identify the config coverage or fixture. |
| `tests/ugs_test/private/ugs_distribution_test.cpp` | `tests/ugs_test/private/distribution_test.cpp` | Identify the distribution coverage or fixture. |

### `unreal_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/unreal_test/private/unreal_environment_test.cpp` | `tests/unreal_test/private/environment_test.cpp` | Identify the environment coverage or fixture. |
| `tests/unreal_test/private/unreal_operation_test.cpp` | `tests/unreal_test/private/operation_test.cpp` | Identify the operation coverage or fixture. |
| `tests/unreal_test/private/unreal_targets_test.cpp` | `tests/unreal_test/private/targets_test.cpp` | Identify the targets coverage or fixture. |
| `tests/unreal_test/private/unreal_test.cpp` | `tests/unreal_test/private/adapter_test.cpp` | Identify the adapter coverage or fixture. |

### `workflow_test`

| Current path | Final path | Reason |
| --- | --- | --- |
| `tests/workflow_test/private/workflow_contract_fixture.hpp` | `tests/workflow_test/private/engine_contract_fixture.hpp` | Identify the engine contract fixture coverage or fixture. |
| `tests/workflow_test/private/workflow_environment_test.cpp` | `tests/workflow_test/private/environment_requirements_test.cpp` | Identify the environment requirements coverage or fixture. |
| `tests/workflow_test/private/workflow_publication_test.cpp` | `tests/workflow_test/private/publication_test.cpp` | Identify the publication coverage or fixture. |
| `tests/workflow_test/private/workflow_test.cpp` | `tests/workflow_test/private/planning_test.cpp` | Identify the planning coverage or fixture. |

## Retained paths

Each group includes all paths at the audit base under the listed prefix after subtracting the move rows above. The root names are listed exactly. A retained path can require reference edits during the migration.

| Set | Count | Ownership and naming decision |
| --- | ---: | --- |
| Repository root | 11 | Repository, Git and contribution interfaces. Keep `.clang-format`, `.clang-tidy`, `.editorconfig`, `.gitattributes`, `.gitignore`, `CHANGELOG.md`, `CONTRIBUTING.md`, `DarkHephy.sln`, `LICENSE`, `README.md` and `credits.txt`. Release packaging reads the licensing inputs `LICENSE` and `credits.txt` by name. |
| `.github/` | 3 | GitHub workflow discovery and existing entry scripts. Keep `health.yml`, `release.yml` and the Windows CLI runner path. |
| `build/` | 56 | Native build owners. Keep solution project identities, MSBuild project/props/targets extensions, project stem and `_test`/`_fixture` conventions, `DarkHephy.natvis` registration and `tests.runsettings`. |
| `docs/` | 39 | Documentation and qualification owners. Keep published Markdown slugs, `README.md`, CSV evidence and historical hash/path references. |
| `examples/` | 33 | Example and integration owners. Keep Dark Hephy `Build.dh` and imports, PowerShell verb-noun scripts, CircleCI `config.yml`, GitLab example, Jenkins `Jenkinsfile`, TeamCity `settings.kts`, Horde manifests and Perforce setup files. |
| `fixtures/` | 26 | QA and Unreal owners. Keep engine conformance `Build.dh`, Unreal `.uproject`, `.uplugin`, `Default*.ini`, module filenames and `.Build.cs`/`.Target.cs` rules. Keep named, ambiguous and invalid target identities as qualification inputs. |
| `python/` remainder | 82 | Keep purpose-scoped tools and suite paths, `pytest.ini` discovery, characteristic JSON names used by the evidence harness, shell formatting entry points and the secret worker protocol entry point. |
| `src/` remainder | 51 | Keep owner-private names with clear scope or platform behavior. The composition root’s `production/` group distinguishes wiring from process startup. CPP-02 still updates relevant include lines. |
| `tests/` remainder | 5 | Keep the approved cross-domain integration descriptions and synthetic engine fixture pair. The physical owner remains the MSTest project. |

The retained native test files are `tests/directory_test/private/artifact_archive_delivery_test.cpp`, `tests/directory_test/private/unreal_workflow_environment_test.cpp`, `tests/directory_test/private/workflow_publication_integration_test.cpp`, `tests/synthetic_engine_test/private/synthetic_engine.cpp`, `tests/synthetic_engine_test/private/synthetic_engine.hpp`.
