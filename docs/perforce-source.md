# Perforce source identity

Set the source binding in the worker launcher. On Windows, the adapter supports an existing stream client on a case-insensitive P4 Server. The stream client must map one complete stream to one local root and grant read access across each inspected scope. The project scope is the directory containing the selected `.uproject` and its descendants. The engine scope is its `Engine/` subtree. Connections use TLS with a pretrusted server or TCP loopback through a trusted local service or forward.

| Worker setting | Value |
| --- | --- |
| `DARKHEPHY_SOURCE` | `perforce` selects Perforce for the project. Use `git` or `directory` to select that project source when both providers are detectable. |
| `DARKHEPHY_P4_ROOT` | Absolute root of the selected client. |
| `DARKHEPHY_P4_EXE` | Absolute path to an operator-installed `p4.exe` outside the client. |
| `P4PORT`, `P4USER`, `P4CLIENT` | Explicit endpoint, user and existing client in the launch environment. Keep the connection on the operator side of the workspace trust boundary. |
| `P4TICKETS`, `P4TRUST` | Absolute protected ticket file and, for TLS, the known server trust file. Use scoped credentials outside the client. |
| `DARKHEPHY_P4_PROJECT_CHANGE` | Optional submitted project changelist. Specify it when deletions make a snapshot newer than its surviving file revisions. |

The CLI executes the absolute operator-selected P4 binary with a private response channel. It reads client, view, mapping and protection evidence and ignores workspace P4 configuration and ignore rules. Source sync and source open operations belong to the operator. A separate exact-path publisher client can submit verified UGS archives. [Perforce publication](ugs-perforce-publication.md) [P4 client](https://help.perforce.com/helix-core/server-apps/cmdref/current/Content/CmdRef/p4_client.html) · [P4 protections](https://help.perforce.com/helix-core/server-apps/cmdref/current/Content/CmdRef/p4_protects.html)

`doctor` and `plan --json` expose the project source state as `verified`, `modified`, `inconsistent` or `unavailable`. The adapter reads the submitted change of each synced file revision and compares the full have set with the project snapshot at the selected change. By default the newest submitted revision in that set selects the candidate snapshot. Opened, missing, externally edited and added files prevent verified source reads. A deliberate older clean sync remains valid even when the server has later submissions. [P4 have list](https://help.perforce.com/helix-core/server-apps/cmdref/current/Content/CmdRef/p4_have.html) · [P4 diff](https://help.perforce.com/helix-core/server-apps/cmdref/current/Content/CmdRef/p4_diff.html) · [P4 reconcile preview](https://help.perforce.com/helix-core/server-apps/cmdref/current/Content/CmdRef/p4_reconcile.html)

The project code changelist uses UE 5.9's default UnrealGameSync code extensions within the project scope, bounded above by the project changelist. A project with checked-in UnrealGameSync configuration reports code evidence as unavailable. The engine import, project change, project code change and the editor archive's eventual submit are separate facts. [P4 changes](https://help.perforce.com/helix-core/server-apps/cmdref/current/Content/CmdRef/p4_changes.html)

`package.name = "Harbor-${changelist}"` reads the integer project changelist. `$revision` supplies the same value as a decimal string for Perforce. Strict packages require a verified snapshot under a Perforce binding. Perforce package outputs default to worker temporary storage. Select an external path when overriding the output. Publication receipts can carry the project revision, project changelists and engine import provenance.

Editor bundles use a separate stream snapshot and code changelist. A verified game project changelist still supplies `$changelist` for game package naming. [UGS editor bundles](ugs-editor-bundles.md)

## Engine import attestation

The recipe recognizes Epic commit `3eff67728f3af055923319b71972e86b39cc77bd` with source version 5.9.0 and `Build.version` changelist 0. Use an operator-owned import manifest outside the client. Give the worker its absolute path through `DARKHEPHY_P4_IMPORT` and its independently pinned lowercase SHA-256 through `DARKHEPHY_P4_IMPORT_SHA256`. Protect both independently of the checkout. Dark Hephy checks the endpoint and depot scope, the submitted import change, the complete synced Engine file set, first revisions, binary types and executable flags, local modifications and local SHA-256 values. A valid import provides the Epic revision and the separate Perforce import changelist.

Prepare the import in a separate protected local directory with `python/provisioning/perforce_engine_import.py`. The default invocation inspects the pinned Git tree and prints aggregate counts. The optional `--review-output` produces the private exclusion list. Review every exclusion against the worker's targets and dependency requirements. Pass the reviewed list with `--reviewed-exclusions` when staging or attesting. The tool rejects case aliases, nonblob objects and symlinks. It stages exact Git blob bytes from `Engine/`, classifies the executable bit and emits the explicit Perforce type inventory. Review tracked ignore conflicts before adding explicit paths with the listed `binary` or `binary+x` type. Byte-preserving types avoid line-ending and keyword conversions. [P4 file type modifiers](https://help.perforce.com/helix-core/server-apps/cmdref/current/Content/CmdRef/file.types.synopsis.modifiers.html)

Approve reader access, licensing, capacity and recovery before staging or transferring private source. Submit only the reviewed files in an isolated client. Verify the submitted archives and clean-sync exactly that change. Use `--attestation` with `--endpoint`, `--depot-engine` and the actual `--change` to regenerate the evidence from the pinned Git objects. Hash the protected manifest through an operator process and validate the clean client. Keep payloads, inventories and manifests in private storage.

The pinned `Engine/Source/Developer/DerivedDataCache/` tree contains build inputs. Review its explicit paths for the Perforce ignore override. If an earlier import omitted this module, submit only the missing pinned files as first revisions. Generate the complete combined attestation with the supplemental `--change`, the original manifest via `--previous-attestation` and its independently pinned SHA-256 via `--previous-attestation-sha256`. The combined manifest records each file's submitted changelist and retains the original byte checks. Sync and verify the combined snapshot in a clean client. UGS verifies tracked Engine files against the pinned SHA-256 inventory, checks the entire stream for opened or added files, and checks edits and deletions against the have list for files outside Engine.

The attestation covers the imported source tree. Provisioning GitDependencies, generated engine products and their trust evidence requires a separately qualified worker preparation path. Use a clean source sync for this inspection.


## ADP-03 requalification for DIST-02

On the qualified standard Windows worker, repeat source plan and doctor with the pinned import
and an older clean project sync. Exercise the mixed, modified and unavailable cases, followed by
the authorized Editor build, verified UGS archive publication and pinned readback or replay.
Verify project, stream and Editor code changelists against the plan and receipts. Repeat the UGS
application update and replay if the release qualifies that path. Record the worker, tools,
source identities, receipt evidence, grant scope and the disposition of each case under ENG-05.
Use private storage for server and depot evidence. Local fixtures do not establish these live results.
