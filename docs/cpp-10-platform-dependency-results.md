# CPP-10 platform and dependency results

The draft starts at 5509388 (0.6.29) and declares patch version 0.6.30. The
[CPP-08 inventory](cpp-08-exception-sites.md) continues to describe its CPP-07 base. The
same syntax-aware scanner reproduced that inventory byte for byte and measured the table
below. The initial draft column records the first CPP-10 commit before Provisioning and
Perforce completion. Indirect effects and standard-library failures were reviewed at
their call sites.

| Owner | CPP-08 throw / catch / try / noexcept | Initial CPP-10 throw / catch / try / noexcept | CPP-10 completion throw / catch / try / noexcept |
| --- | ---: | ---: | ---: |
| Platform contracts | 17 / 2 / 2 / 4 | 0 / 5 / 5 / 3 | 0 / 5 / 5 / 3 |
| Platform services | 45 / 1 / 1 / 7 | 0 / 0 / 0 / 7 | 0 / 0 / 0 / 7 |
| Environment contracts | 6 / 0 / 0 / 0 | 0 / 0 / 0 / 0 | 0 / 0 / 0 / 0 |
| Environment | 1 / 2 / 2 / 0 | 0 / 0 / 0 / 0 | 0 / 0 / 0 / 0 |
| Provisioning | 88 / 16 / 11 / 1 | 55 / 23 / 13 / 1 | 0 / 12 / 8 / 1 |
| Source evidence | 2 / 0 / 0 / 0 | 0 / 0 / 0 / 0 | 0 / 0 / 0 / 0 |
| Git | 11 / 1 / 1 / 0 | 0 / 1 / 1 / 0 | 0 / 1 / 1 / 0 |
| Perforce | 13 / 10 / 6 / 0 | 10 / 9 / 3 / 0 | 0 / 3 / 2 / 0 |

The immediate CPP-09 base differs from CPP-08 by one Perforce tagged JSON catch and try.
The tagged response reader checks the shared JSON result, narrows its output to
requested fields and returns owned errors without quoting the response. A no-match
warning remains successful only when the call allows it. Submit failure still triggers
exact depot-head and byte readback before the caller can accept a publication.

Language imports and operator paths call the shared checked UTF-8 converters directly.
The private CPP-09 Language conversion bridge is removed. Filesystem conversion
catches cover individual standard-library calls. Git catches the random-device failure
while reserving private scratch. Git keeps a known revision when status inspection fails
and reports it with unknown cleanliness. Project selection and engine pin inspection
use separate source query results.

Environment carries an unresolved recipe in preview and returns the underlying failure
in strict mode. Activation verifies the entire requirement set before applying child
environment entries. Provisioning validates the granted provider and payload before and
after acquiring the destination lock. USTAR extraction checks reads, writes and close
status and removes a failed member. Recovery decoding retains the stored state,
component bits, exit code and boot sequence.

## Audit reconciliation

Provisioning now propagates checked status from directory pins, lock acquisition,
directory traversal, record writes, restricted token and job setup, child exit and
diagnostic reads, protected profiles, and registry operations. Recovery preserves
missing journal data as an optional value and keeps restart, cancellation, interrupted,
and partial-install states distinct. A committed receipt continues to authorize
reuse when private staging debris cannot be reclaimed safely. Its owner marker
supports the next reclamation.

Perforce validates endpoint, client, and ticket isolation with owned, redacted results.
Read and write failures propagate without quoting the child response or operator
credentials. Scope and numeric parsing distinguish no matching records, malformed
evidence, and a known revision. The project observation projects a failed inspection
into its existing unavailable snapshot. Engine and editor inspection return checked
failures. A submit request issues one write and then verifies the exact depot head,
its changelist evidence, and the retained bytes before returning a receipt. Failed
application materialization reclaims its newly reserved scratch. A failed archive
read preserves the primary failure if cleanup also fails.

| Boundary | Owner and handoff |
| --- | --- |
| Standard-library path conversion and Git scratch randomness | Platform Contracts and Git catch at the dependency calls. Existing noexcept declarations cover handle moves, cleanup, and status accessors. |
| Artifact payload resolution, component policy, measurement, copy, hashing, and archive version policy | CPP-11 Artifacts owns the file evidence APIs. Provisioning and Perforce translate failures at the calls. The Artifact checkpoint still uses the existing void callback and exception adapter to abort an in-progress copy immediately. |
| UGS application source, publication, and other workflow effects | CPP-11 UGS and Unreal still consume throwing callback ports. Composition adapts the checked Perforce results there. CPP-11 Directory/SMB and HTTP retain their existing effect adapters. |
| Protected profile parsing, managed setup probes and work callbacks, CLI rendering | CPP-12 Application and composition own these callback implementations. Provisioning checks native results before invoking the callbacks and translates legacy failures at the callback boundary. |

The [CPP-11 migration](cpp-11-artifact-adapter-results.md) records the retirement of the artifact and UGS/Unreal bridges above and the composition seams that remain for CPP-12.

## Initial draft verification

- The Platform Services red build reported MSVC C2039 when the new tests called
  result accessors on the old string-returning APIs. The Environment red build exposed
  the missing checked bounds factory and readiness result. The Perforce red build
  could not find the new tagged response contract.
- The retained 0.6.29 Release binary passed all six ENG-04 cases. Its SHA-256 was
  B660C2B85A86168777E4751D260E94262742FC60829CFFB1045793A2BF75584F.
- The Linux and macOS Release MSBuild plans each matched 27 targets, 118 sources,
  63 dependency edges and 20 archives. These plans were evaluated on Windows.
- Local P4 coverage uses controlled tagged records and the offline CLI fixtures.
  Live Perforce, SMB, HTTP, Unreal, elevated installer and reboot qualifications,
  plus native Linux and macOS build and runtime checks, remain pending.

- The analyzed MSVC v145 x64 Release candidate reported 0.6.30. MSTest reported
  270 passed and 11 opt-in skips under the ENG-05 reporting rules. All six ENG-04
  cases and the 34-case focused regression selection passed. The candidate binary
  SHA-256 was 26AFD14330EBB7BE75D44C5C554E8525B0CC3F5E2F009AE497708856B4AB0234.
- Python 3.14.3 and pytest 9.2.0 reported 726 passes and 75 skips for the non-release
  suite. The separate offline release run passed all 70 cases. The provisioning tests
  emitted 16 existing deprecation warnings for PurePath.is_reserved.
- The release engineering gate found zero blocking findings, legacy identities or
  exception records. Formatting and whitespace checks passed. The test logs,
  qualification reports and exception-site details are under the ignored out/cpp10
  directory in the reusable checkout.

- Windows Release parity matched 50 targets, 184 sources, 114 dependency edges and
  20 static archives. All 75 public headers compiled independently. The actual
  compile and link checks verified /GR-, /EHsc, the typed result probe and the
  synthetic engine's Unreal-free link inputs.

## PR 110 compiler portability correction

Ubuntu 22.04 Clang rejected the captured structured binding in the managed
installer preview diagnostic. The diagnostic now captures an ordinary reference
to the recipe name. The recipe selection and diagnostic text are preserved.
[Native health run](https://github.com/ocarizr/dark-hephy/actions/runs/51448054066)

Clang 22.1.3 on Windows syntax-checked the corrected C++20 translation unit with
warnings as errors, exceptions enabled and RTTI disabled. A C++17 compatibility
control reproduced the structured-binding capture rejection and accepted the
ordinary reference. The analyzed MSVC v145 Release Provisioning build passed,
with 33 MSTest passes and two opt-in skips. The engineering and formatting
checks passed locally.

## Completion validation

The completion changes use the controlled Provisioning process and recovery
fixtures and add cases for malformed installer argument encoding, unreadable
provisioning inventory, and invalid or overflowing Perforce numeric evidence.
ENG-05 qualification reports track opt-in Windows installation and recovery,
Perforce, Unreal, SMB, and HTTP cases separately. Native macOS and Linux results
are recorded by the PR's hosted health matrix. Windows-host projections check
the graph independently of those runner results.
