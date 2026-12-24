# CPP-08 exception audit and migration handoff

This audit covers tracked handwritten C++ under `src/` and `tests/` at CPP-07's merged
`31888fa394cc47081353c59fd0efc2dcc01852e9`. The [site inventory](cpp-08-exception-sites.md)
lists occurrences by domain, file, function or declaration, and gives line links at that commit.
The [shared result contract](cpp-08-result-contract.md) is available for CPP-09 through CPP-12.
Those tasks own the changes to production flow. The [CPP-09 reconciliation](cpp-09-core-results.md)
records the migrated core sites and the remaining dependency boundaries. [Phase F roadmap](milestone-7-engineering.md#phase-f--c-conventions-rtti-and-explicit-errors)

## Reproduce the counts

From the repository root with the [engineering dependencies](../python/engineering/requirements.txt)
installed, regenerate the inventory and compare it with the committed copy.

```powershell
python -m python.engineering.exception_sites 31888fa --output out/cpp08-exception-sites.md
git diff --no-index docs/cpp-08-exception-sites.md out/cpp08-exception-sites.md
git grep -n -w throw 31888fa -- src
git grep -n -w -E 'current_exception|rethrow_exception|exception_ptr|exceptions' 31888fa -- src tests
```

The [generator](../python/engineering/exception_sites.py) reads Git archive bytes, reconciles
standalone keyword tokens from a comment- and literal-aware scan with the C++ syntax tree,
and fails on disagreement. The tree supplies callable, declaration and handler context.
Counts include source in alternative preprocessor branches and headers once each. They
count source sites across supported hosts. Template instantiations, dependency internals,
compiler-generated cleanup, implicit exception specifications and unexpanded macro output
are outside the count.

| Base tree | Throw and rethrow expressions | Bare rethrows within that count | Catch clauses | Try blocks | Explicit `noexcept` | Files with sites |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Production | 738 | 17 | 84 | 72 | 13 | 147 |
| Tests and fixtures | 17 | 2 | 17 | 17 | 0 | 20 |

The production word search reports 739 throw lines. The extra line is the contract comment in
`src/unreal/public/environment.hpp:100`. The word counts for `catch`, `try` and `noexcept`
match the site counts. A substring search also matches spellings such as `nothrow` or `entry`.
Execution's `std::rethrow_exception` is an additional propagation call. Its `std::exception_ptr`
and `std::current_exception()` carry the failure between collection and the composition renderer.

Production operands include 347 `std::runtime_error`, 233 `std::invalid_argument`,
48 `std::logic_error`, 76 provisioning `Error`, five calls to the UGS `invalid` factory,
three Perforce `EvidenceError`, two Application `MachineRecoveryBlocked`, six explicitly
constructed `filesystem_error` and one explicitly constructed `system_error`. The remaining
17 are bare rethrows. The inventory includes the declaration and use sites for each explicit
`noexcept`. The operands describe the source form. Runtime types and additional exceptions
raised while constructing operands or by dependencies are outside these totals.

## Production handler review

Source files are under the corresponding domain private directory unless a different path is given. Line numbers identify handlers on
the merged base. Open the site inventory for exact functions, signatures and locations.

| Owner and task | Base handlers and why they exist | Migration and evidence |
| --- | --- | --- |
| Workflow, CPP-09 | `eligibility.cpp:154`, `package_binding.cpp:115`, `planning.cpp:30` attach source spans to invalid constraints, package names or step errors. | Forward errors with the same field, byte span and diagnostic order. Compare invalid and valid format 1/2 definitions and deterministic plans. |
| Platform, CPP-10 | `platform_contracts/public/windows_files.hpp:59,97` closes acquired handles before rethrow. `platform_services/private/process_windows.cpp:383` terminates the job before propagating the original launch or supervision failure. | Acquire into scoped owners before follow-on work. Preserve close/termination and the primary error, including setup failure, cancellation and timeout. Verify no child or handle survives the failed path. |
| Environment and Git, CPP-10 | Environment `dependency_inspection.cpp:110` maps a filesystem error to undetectable. At 140, preview turns failure into evidence and strict inspection rethrows. Git `workspace.cpp:459` preserves a known revision with unknown status. | Keep undetectable, missing and ready distinct and test preview vs strict. Cover clean, dirty and unknown, with a retained revision when status alone fails. |
| Provisioning, CPP-10 | `machine_phase_windows.cpp:147,212,217,290,295` maps cancellation and preparation errors to journal outcomes. `machine_process_windows.cpp:251,259` handles observation failure and separately records failed worker stop or partial changes. | Preserve authoritative terminal states, staged-vs-applied distinctions and restart evidence. Exercise denied, integrity, cancellation, stop failure, restart and retry without duplicating effects. |
| Provisioning, CPP-10 | `preparation_preview.cpp:161,165,244,283` maps typed denials and environmental failures into preview unavailability or a recovery reason. `setup.cpp:94,99` handles cancellation, propagates hard failures and preserves actionable setup context. `setup_host_windows.cpp:249,548,552` removes failed workspace setup and passes through or translates protected staging failures. | Carry the provisioning failure kind and recovery record at the owner boundary. Test failure before commit, failed cleanup, and restart/replay without losing the original cause. |
| Perforce, CPP-10 | `client_windows.cpp:149` rejects malformed tagged data. `provider_detail.hpp:172` redacts client launch failure. `engine_import_windows.cpp:288,292,358,362` preserves deliberate `EvidenceError` and masks other errors with safe import or stream diagnostics. `snapshot_windows.cpp:251,255,259` returns unverified local paths, deliberate evidence errors or incomplete evidence. | Return typed parse, launch, path and evidence failures. Verify malformed or incomplete response, pinned identity and safe diagnostics with fixture data. |
| Perforce, CPP-10 with CPP-11 consumers | `archive_publication_windows.cpp:353` ignores a submit response failure and checks actual head because the server might already have committed. | Reconcile through exact-path head/readback after uncertain response. Cover committed-with-lost-response, mismatch and replay. |
| Artifacts and Directory, CPP-11 | Artifacts `product_names.cpp:75` rewords an invalid portable stem. Directory `provider_windows.cpp:64,124,131` permits recoverable staging cleanup to fail and keeps the primary error. At 183 and 323 a matching final directory enables replay. `store_windows.cpp:176` validates latest bytes after a potentially committed SMB rename. | Explicitly inspect same-result, conflict and interrupted outcomes. Preserve recoverable staging markers and replay ownership. Verify lock-holder recovery, conflicting destination, interrupted copy and lost response with identical and mismatched receipts. |
| Unreal discovery and qualification, CPP-11 | `engine_discovery.cpp:115,140,144,161,192` renders metadata and source/tool blockers or permits optional module identity. `packaging_discovery_windows.cpp:217,247,303` discards unreadable fingerprints, adds selected-engine context or keeps basic capabilities without optional tools. `prerequisite_inspection_windows.cpp:384,403` records undetectable checkout facts. | Preserve optional vs required evidence, availability separate from capability, and properties for Launcher/source variants. Exercise missing, invalid or inaccessible metadata, tools and receipts. |
| Unreal targets, CPP-11 | `project_discovery.cpp:68,206,247` marks unresolved rules, unknown project kind or inspection blockers. `stock_targets.cpp:90` skips unusable receipts. `target_metadata.cpp:473` returns absent metadata. `targets.cpp:72,358,407,525` maps gaps to blockers, unsupported or unknown eligibility. | Return observations or failures as applicable. Keep known unsupported separate from missing facts and require valid stock receipts. Test code/content projects, ambiguous rules, and absent, unreadable and malformed inputs. |
| Unreal operation and evidence, CPP-11 | `build.cpp:33,48` writes launch failure/cancellation or evidence-unavailable reports. `editor_evidence.cpp:215` marks invalid Smoke. `ordinary_package.cpp:222,236` records evidence failure or cancelled/failed package and rethrows. `package_windows.cpp:133,174,205,248,315` collects diagnostics and writes failed reports. At 174 missing evidence is conditional on policy. | Propagate typed lower/run/collect failures without losing reports or native status. Cover nonzero child exit, cancelled operation, optional vs required evidence, completed nonzero passing Smoke, malformed Smoke and strict stage/content/boot failure. |
| Application, CPP-12 | `publication_policy.hpp:432` re-anchors a path template error or rethrows. `secret_access.hpp:147,212` normalizes worker or consumer exceptions to a safe unavailable diagnostic. | Preserve source location and redaction through typed propagation. Verify denied, cancelled and failed private response paths and credential cleanup. |
| Execution and composition, CPP-12 | Execution `step_execution.cpp:283` stops sequencing and stores an exception pointer with existing failure or cancellation status. Composition `production/publication_run.hpp:137` rethrows after rendering. `production/workflow_run.cpp:232` writes the environment report before propagating. `production/commands.cpp:74` annotates an asset error. `startup.cpp:40,72` returns absent optional context. | Carry a typed failure in the execution report and preserve first failure, report ordering, optional context and exact exit behavior. Exercise downstream stops, collection failure, cancelled steps, failed environment setup and publication errors. |
| CLI and entry points, CPP-12 | `command_line.cpp:423,438,443` renders machine recovery and maps input errors to exit 2 and operation failures to exit 3. `entry_posix.cpp:18` and `entry_windows.cpp:19` are outer process diagnostics. | Render typed command outcomes and recovery evidence at the CLI after orchestration. Test JSON/text, stderr and exit codes. Any outer unexpected-exception handler needs a separate rationale for its actual boundary and a redaction review. |

The three repository-defined exception classes carry different data. `dh::provisioning::Error`
in `provisioning/public/preparation.hpp:16` carries `Failure` categories used in trust-boundary
and cancellation decisions. CPP-10 owns their explicit representation. Perforce
`EvidenceError` in `perforce/private/provider_detail.hpp:43` marks deliberate evidence
diagnostics for preservation through the redaction boundary. CPP-10 owns safe error mapping
at the evidence producer. `MachineRecoveryBlocked` in `application/public/command_ports.hpp:128`
carries the machine recovery report. CPP-12 owns its explicit propagation after CPP-10 supplies
the typed provisioning outcome. Link each to preservation tests before changing the throw sites.

### Throw-only seams

| Migration | Scope on the base | Handoff |
| --- | --- | --- |
| CPP-09 throw-only paths | Syntax tokenization, language binding and interpolation, build-spec validation, content-policy normalization and model JSON helpers | Return typed parse, binding and validation failures in the original order. Cover malformed syntax and input, unsupported operation/target and invalid content policy. Preserve formats, spans and wording. |
| CPP-10 throw-only paths | Platform process and filesystem status, Environment recipe resolution, provisioned archive/receipt validation and source-evidence selection | Separate native dependency status, malformed evidence and policy denial. Exercise short reads, inaccessible paths, invalid package data, cancelled preparation and reproducible source observations. |
| CPP-11 throw-only paths | Artifact inventory and archive/receipt checks, directory and HTTP write/readback, engine lowering, and UGS config/archive/replay | Return typed format/conflict/transport/evidence failures at the owner. Keep authorization, commit confirmation, invalid receipt, supported capability and retry distinctions. Cover retry of a matching commit and rejection of mismatched contents. |
| CPP-12 throw-only paths | CLI arguments, application definitions/authorization, command dispatch and workflow composition | Propagate caller input failures and recoverable operational errors to the existing CLI presentation, preserving structured reports, exit codes, redaction and effect sequencing. |

## Implicit throwing boundaries

The site census alone cannot identify the exceptions produced by a call graph or prove
a library expression safe. The following searches locate concrete review queues on the
same base. Ownership follows the emitting domain even where the next consumer migrates later.

```powershell
git grep -n -E 'fs::(canonical|weakly_canonical|current_path|status|file_size|rename|copy|remove|directory_iterator|recursive_directory_iterator)\b' 31888fa -- src
git grep -n -E '\.exceptions\(|[io]fstream|streambuf|std::regex(_search)?\b' 31888fa -- src
git grep -n -E '\.at\(|\.value\(|std::get<|std::visit|std::(thread|jthread|async)\b' 31888fa -- src
git grep -n -E 'CreateProcess|WaitForSingleObject|WinHttp|BCrypt|std::function' 31888fa -- src
```

| Queue and owners | Failure contract and treatment |
| --- | --- |
| Paths, directory enumeration and file mutation. Platform/Environment/Provisioning/Source (CPP-10), Directory/Artifacts/Unreal (CPP-11), startup (CPP-12). | Use individual status/iterator/rename error-code operations where their contracts support it and inspect every error. Distinguish missing, permissions, a raced directory and uncertain remote commit. Error-code overloads can still allocate or call potentially throwing code. Treat path construction, conversion and diagnostic formatting separately. `environment/dependency_inspection.cpp:110`, `darkhephy/startup.cpp:40`, and `unreal/engine_discovery.cpp:140,192` are candidates for narrowing to a single unavoidable throwing filesystem/encoding call if the owner cannot use a suitable checked operation. Translate only its typed failure, with bounded redaction and a fixture for the actual operation. |
| Repository-owned stream I/O. Platform and Perforce (CPP-10), UGS and Unreal (CPP-11), application/CLI output (CPP-12). | `platform_services/private/files_and_argument_quoting.cpp:28`, `perforce/private/archive_publication_windows.cpp:179`, `ugs/private/receipts.cpp:14` and `application_update.cpp:264`, and Unreal's build evidence, build report, ordinary package, source setup and Editor build code enable exceptions on stream state. Migrate owned open/read/write/flush/close and atomic replacement to explicit checks. Distinguish expected EOF, truncated metadata, short writes and failed final commits. A default exception mask does not prove construction, stream buffers, locale work, size growth or client-supplied callbacks safe. A necessary third-party stream catch belongs around the direct call and translates its documented `std::ios_base::failure`. |
| Lookup, conversion and alternatives. Models/Language/Workflow (CPP-09), Environment/Perforce/Provisioning (CPP-10), Unreal/UGS (CPP-11), Application/CLI/composition (CPP-12). | `models/public/json_fields.hpp:302`, `language/private/field_reads.cpp:41,47`, `workflow/private/step_resolution.cpp:20`, `perforce/private/client_windows.cpp:157`, `unreal/private/editor_bundle_windows.cpp:395`, `ugs/private/editor_archive.cpp:69` and `darkhephy/private/production/workflow_run_publication.cpp:94` show input, evidence or invariant boundaries. Use checked lookup, `get_if`, validated indices or explicit visitation as appropriate. Prove previously checked invariants, including guarded `at` and `get` uses, and test missing keys and bad variants. Numeric parsing can use `from_chars` with full consumption and range checks. |
| Regex and callbacks. UGS (CPP-11), Platform/Source (CPP-10), Execution/composition (CPP-12). | `ugs/private/config.cpp:46,59` constructs and calls a standard regex. Prefer a checked parser if equivalent. If retaining a regex call that can fail with `regex_error`, isolate it, translate the typed library failure and test malformed input plus plan/replay compatibility. Check callable presence and document whether each callback can fail. Narrow dependency catches to the direct effect and translate before control enters execution. |
| Native process, provider and cleanup. Platform/Provisioning/Perforce (CPP-10) and Directory/HTTP/Unreal/UGS (CPP-11). | Win32, POSIX and WinHTTP return status or handles. Capture native status at the operation, keep RAII release separate from observable close/stop/commit failures, and preserve primary errors. Distinguish launch failure, nonzero exit, deadline and cancellation. A shell, worker, Git, P4 or Unreal process is a status boundary. Broad C++ catches around repository wrappers do not justify dependency exemptions. Test post-effect verification and readback following an ambiguous response. |

Allocation and length failures, throwing library/user callbacks, path and locale conversions,
thread creation and joins, and payload copy/move remain potentially exceptional at the
language or library boundary. The migration targets expected, recoverable internal failure.
It does not promise recovery from resource exhaustion or permit a `noexcept` promise based
on a routine result path alone. Any dependency catch proposed for retention needs an owner,
exact call and exception type, a reason a checked interface is unsuitable, a typed translation,
and a test of the external failure and resulting diagnostic.

[CPP-11 reconciliation and handoff](cpp-11-artifact-adapter-results.md) records the current adapter inventory and the retained UTF-16 dependency translation.

## CPP-13 checks and migration evidence

[CPP-12 reconciles the final Phase F.3 call paths and dependency boundaries](cpp-12-command-execution-results.md).

- Check explicit internal `throw`, wrappers that rethrow or store exception pointers, and broad,
  empty or suppressing catches in production. Exercise negatives for a repository-owned throw
  inside an allowlisted boundary, an unjustified catch-all, a rethrow and hidden propagation in
  an exception pointer. Track reviewed dependency translation by owning function and failure type.
- Check fallible owned I/O and unobserved results at the seam. Include fixtures for ignored
  error codes, unchecked stream open/flush/close, discarded result and incorrectly asserting
  success when a receipt or evidence field is missing.
- Review each explicit and inferred `noexcept` operation against its actual callees. The base
  explicit sites are host enum queries, cancellation flag reads, credential byte clearing,
  handle cleanup/discard and a handle move. Keep the guarantee only with tested nonthrowing
  operations and separate failure reporting where a caller needs it. Add a negative test for
  `noexcept` wrapping a throwing callback or allocating I/O, and retain CPP-07 exception support.
- Native tests and fixtures have their own inventory. Assertion helpers, deliberate thrown
  failures in the synthetic and execution paths, worker diagnostic exits and cleanup scaffolding
  serve test purposes. Keep dependency/unwinding tests where meaningful. Update production
  failure injection to typed results with each seam migration and verify the same diagnostics,
  cleanup, cancellation, blocked work and retry. Keep fixture-only flow out of production.
- CPP-09 owns parser and plan characterization. CPP-10 owns controlled source, workspace and
  provisioning recovery evidence. CPP-11 owns artifact, Unreal and UGS reports, replay and
  verified readback. CPP-12 owns exit/diagnostic contracts, stop behavior and adapter isolation.
  Record actual native and pytest evidence using the Milestone 7 scorecard. Live qualification
  and the 0.7.0 decision remain DIST-02 work.
