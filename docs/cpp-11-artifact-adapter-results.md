# CPP-11 artifact and adapter results

Phase F.3 uses the shared [C++20 result contract](cpp-08-result-contract.md) at
artifact verification, delivery, and engine adapter boundaries. The migration
starts from main at `b4882bb` (0.6.30). This task uses patch version 0.6.31.
DIST-02 owns the 0.7.0 release and live qualification.

## Exception inventory reconciliation

The [CPP-08 site inventory](cpp-08-exception-sites.md) remains an immutable
historical record. The counts below use the same C++ syntax tree and lexer check
on production sources at the CPP-08 base, CPP-10 merge, and CPP-11 candidate.
Each cell shows throw/rethrow, catch, try, and noexcept counts in that order.

| Owner | CPP-08 `31888fa` | CPP-10 `b4882bb` | CPP-11 |
| --- | --- | --- | --- |
| Artifacts | 66 / 1 / 1 / 0 | 66 / 1 / 1 / 0 | 0 / 0 / 0 / 0 |
| Directory and SMB | 26 / 6 / 6 / 0 | 26 / 6 / 6 / 0 | 0 / 0 / 0 / 0 |
| Engine contracts | 1 / 0 / 0 / 0 | 0 / 0 / 0 / 0 | 0 / 0 / 0 / 0 |
| HTTP | 23 / 0 / 0 / 0 | 23 / 0 / 0 / 0 | 0 / 0 / 0 / 0 |
| UGS | 29 / 0 / 0 / 0 | 29 / 0 / 0 / 0 | 0 / 0 / 0 / 0 |
| Unreal | 198 / 29 / 28 / 0 | 198 / 29 / 28 / 0 | 0 / 1 / 1 / 0 |

Unreal's `manifest_text` bounds metadata before decoding BOM-marked UTF-16 UBT
manifests. It catches `std::filesystem::filesystem_error` at the standard
library's UTF-16 path construction and reports `IoFailure`. The path encoding
helper separately checks conversion to UTF-8. Allocation failures remain subject
to the shared result contract. CPP-07 compiler exception and host RTTI settings
apply throughout.

| Owner | Checked operations and preserved outcomes |
| --- | --- |
| Artifacts | Path and component policy, identity and manifest validation, file measurement, digest, verified copy, archive export, ZIP/ZIP64 structure and replay readback return checked errors. Checkpoints carry cancellation through a running copy. The destination guard closes and removes the newly created file before releasing the result. |
| Directory and SMB | Staging ownership and lock checkpoints are checked. An uncertain rename is reconciled against the exact committed receipt and bytes. A matching immutable drop supports replay. Source cleanup and latest updates require confirmed delivery. The first failure survives recoverable staging cleanup. |
| HTTP | Bearer lookup, upload, pending state, response parsing, and confirmation preserve the separation between pre-send failure, uncertain delivery, and verified readback. Recovery uses the existing identity and retained digest. Transport diagnostics exclude bearer values. |
| Engine contracts | Target qualification, project-name policy, and lowering carry checked failures through Workflow. Unsupported, blocked, completed, and evidence-unavailable operation states remain domain outcomes. Execution consumes the typed run port at its existing reporting boundary. |
| UGS | Config, archive and application identity, source qualification, pinned resume, and materialization or publication callbacks use checked receipts and results. Reinspection failures stop the next effect. UGS product delivery retains the expected path, changelist, and byte readback. |
| Unreal | Discovery probes retain optional tools, receipts, and rules as observations with diagnostics. Launch and build reports preserve native exit status. Strict package checks retain Pak/IoStore identity, source graph, inventory, policy, startup and boot proof. Smoke collection requires completed test evidence. Source setup validates the checkout again under the existing lock and stops before the next action after cancellation or a changed source. |

The reconciliation includes status-code filesystem traversal and physical path
identity, with an unavailable identity surfaced before delivery or resume.
It includes standard-library
path conversions and owned streams, checked JSON values, full numeric reads,
process launch status and callback return values. It also includes the CPP-10
consumers of artifact file evidence, portable components, payload resolution,
archive policy and UGS/Unreal ports. Provisioning forwards checked cancellation
through its copy checkpoint. Perforce forwards failure categories and applies its
existing redaction before diagnostics leave the provider.

## CPP-12 handoff

[CPP-12 records the completed command and execution migration](cpp-12-command-execution-results.md).

- Application's command inputs, secret profile access, managed setup and
  publication planning still use its existing exception-based command interfaces.
  The source-setup prerequisite callback translates those failures in production
  composition before returning to Unreal.
- Execution owns conversion of lowering and run failures into step and command
  results. The adapters return typed failures. Native nonzero exits and evidence
  outcomes still use the existing engine collection vocabulary.
- Production composition owns command dispatch, readiness and source handoff,
  cancellation registration, protected profile IO, and reporting. It converts
  checked adapter results where the existing Application or Execution call still
  expects a value or an exception. CLI rendering uses the existing renderer
  boundary for checked artifact names and identity, with its established
  Application and Models dependency boundary.

## Verification

- Red and green used the native interrupted-copy case. The red v145 compile
  reported C2039 for the result accessors on the former `FileEvidence` return.
  The first green Artifacts run reported 13 passed and two opt-in ZIP64 skips.
  Follow-up native cases exercise cancellation before delivery, typed replay IO
  errors, planned target qualification, and UGS config and publication failures.
- The retained 0.6.30 binary passed all six ENG-04 cases. Its SHA-256 was
  `A8215CEB5C9DA5EA05C4A53140B663819BF27DA8D46F14E7A4EBA90547638B50`.
  The 0.6.31 integration binary passed the same six cases and the controlled
  engine substitution, builds, packages and Smoke cases.
- Controlled qualification uses local interruption and competing publishers,
  loopback HTTP, and a disposable loopback Perforce 2025.2 server. The initial
  Perforce 2024.2 fixture rejected the `LimitView` field before running the
  application. The candidate passed all 14 publication and three source tests
  with Perforce 2025.2. It also passed 13 loopback HTTP cases, the local directory
  worker case, three ZIP interoperability and readback cases, 11 engine
  conformance cases, and three synthetic link isolation checks.
- The analyzed MSVC v145 x64 Release build reported 0.6.31 with zero warnings
  or errors. Its binary SHA-256 was
  `A2A45BD519E0A70FC6C6D37A2FA7FCA44559E31D1398EF52A2C504F0E27B2370`.
  ENG-05 reported 275 native passes and 11 opt-in skips, with zero failures or
  blocked cases. The release engineering gate reported zero blocking findings
  and zero exception records. The formatting and whitespace checks passed.
- Python 3.14.3 and pytest 9.2.0 reported 737 passes and 64 skips in the
  non-release suite. The separate offline release run passed 70 cases.
  Perforce source qualification emitted 16 existing `PurePath.is_reserved`
  deprecation warnings.
- Windows Release parity matched 50 targets, 196 sources, 114 dependency
  edges and 20 static archives. All 75 public headers compiled independently.
  The compiler probes verified `/GR-`, `/EHsc`, and virtual dispatch through
  the checked lower and run callbacks with the existing unwinding control.
- Linux and macOS MSBuild Release plans each matched 27 targets, 121 sources,
  63 dependency edges and 20 archives when evaluated on Windows.
- Live Unreal, mounted SMB, live HTTP, elevated setup and reboot, opt-in large
  ZIP64 outputs, and native Linux and macOS execution remain qualification
  coverage. Hosted PR checks are separate from this local evidence.

Local logs, JUnit XML and ENG-05 TRX files are under ignored `out/cpp11` in the
reusable checkout.

## PR 111 build corrections

Linux Release and Linux AddressSanitizer failed to link the typed Perforce
materialization and publication callbacks. The POSIX definitions now match the
public checkpoint signatures and preserve their `Unavailable` responses.
A Windows Clang probe reproduced both undefined symbols before the fix. After
the fix it linked both entry points and verified that materialization declined
the request without invoking its checkpoint or writing output.

Windows Debug rejected unreachable returns in two UGS and Unreal test
callbacks after `Assert::Fail`. The callbacks now record unexpected invocations
and return typed failures, and the tests assert that neither callback ran. The
local v145 Debug solution built cleanly. Debug parity verified 75 standalone
public headers and the effective compiler modes. ENG-05 recorded 275 passes
and 11 opt-in skips, and focused pytest recorded 79 passes and one skip.
[Original Native health run](https://github.com/ocarizr/dark-hephy/actions/runs/51504975061)

The follow-up logs are under ignored `out/cpp11/pr111`. Linux native and
AddressSanitizer passed on the hosted rerun.

### macOS artifact path identity

The hosted macOS build passed, then 21 CLI cases failed during artifact
path authorization. The first follow-up used `std::errc::operation_not_supported`
and the same cases still failed. libc++ uses `std::errc::not_supported`
(ENOTSUP) when `filesystem::equivalent` cannot resolve an operand. Darwin can
distinguish ENOTSUP from EOPNOTSUPP. The corrected fallback uses the libc++
error, probes both operands to confirm absence, and continues comparing
ancestors for aliases.
[macOS CLI rerun](https://github.com/ocarizr/dark-hephy/actions/runs/51568695813/job/159381727130)

The local Clang probe now injects ENOTSUP and requires its value to differ
from EOPNOTSUPP. Six of seven cases failed before the correction and all seven
passed afterward. The cases cover missing operands, an alias above a missing
leaf, permission errors on either operand, and unsupported comparisons.
On Windows, the analyzed v145 Release build finished with zero warnings or
errors. ENG-05 recorded 275 passes and 11 opt-in skips. The affected
characterization and CLI modules recorded 206 passes and seven skips. Local
evidence is under ignored `out/cpp11/pr111-path-enotsup`. Native macOS
verification is part of the hosted check.
