# M7-QUAL-05 production Perforce and UnrealGameSync

**D02-05 remains open.** On 2027-01-01 UTC, the approved QA SSH route timed out before the forward could reach Perforce. The source, publisher and independent-reader tickets and current depot permissions could not be checked. Source, Distribution and the authorized artist-profile owner own the live gates. [DIST-02 ordered closure](https://github.com/ocarizr/dark-hephy/blob/1ab7145fb0d40d136afaedbf4d3bdb4ca7597625/docs/milestone-7-dist02-acceptance.md#ordered-closure-work)

## Candidate and access preflight

| Item | Observation |
| --- | --- |
| Product | Dark Hephy **0.6.37**, commit `aaecd8f7a9eb4015973c722de0ca458fc20907d2`, tree `67382ffa0b035bd3babab755490c250a947dce37`. The Windows executable reported the expected version. Its independently measured SHA-256 was `edf858ea14385231fc305aa0177510ee993a5721023536f26383d79054f43efd`, matching the retained Task 03 provenance and record. [Task 03 handoff](milestone-7-real-unreal-qualification.md) · [Exact-candidate health evidence](milestone-7-exact-commit-health.md#candidate-and-run-selection) |
| Worktree | The retained Git worktree was clean before branching from freshly fetched main `73815d8d3b90c7b7a2701b7ce74e5a053c779849`. The task used the retained CLI and existing QA assets. |
| Relay | The expected local forward was absent. The documented SSH alias resolved to the same approved host, identity and port with no proxy. Two starts on that route used strict saved-host-key checking, BatchMode and loopback on both ends. The diagnostic retry exited 1 with a TCP port 22 connection timeout, before host-key exchange or `p4 login -s`. Neither attempt opened a remote shell or issued a depot command. The prior audit's expired ticket is historical. |
| Worker tools and disk | The retained Windows Perforce CLI passed Authenticode verification and identified itself as 2026.1/3141402. Local free space was 114.1 GiB on the system volume and 302.0 GiB on the qualification data volume. The remote free-space and peak-scratch budget still require confirmation. |
| Engine import input | The 34,493,900-byte retained combined manifest hashes to `4045f9f6b4615140b1c2b7cf258c151229ea2b16f6c329a4174f49265b6c6ee5`, matching its retained independent pin. Its header identifies Epic revision `3eff67728f3af055923319b71972e86b39cc77bd`. The candidate still needs to check the live import, submitted file types and revisions, clean have set and local bytes. [Perforce source verification](perforce-source.md#engine-import-attestation) |

The operator handoff requests restoring the approved route, then checking or renewing the three existing roles locally through masked Perforce login and the designated protected ticket files. The next live check is `login -s` for each identity, followed by read-only checks of the existing client forms, relevant protections, exact mappings, open files, pending changelists and current archive heads. The source, publisher and artist owners must authorize the corresponding QA-only writes and artist session before those phases. This run recorded zero depot commands, submissions and artist actions. The before and after depot scope and byte comparisons are pending.

## Offline checks

| Evidence | Result and scope |
| --- | --- |
| Exact Windows candidate CLI | 19 passed with CPython 3.14.3 and pytest 9.2.0. The selection covered exact and ambiguous definitions, both Editor INI proposal forms, byte-identical proposal replay, conflict refusal, and Editor workflow and UGS application receipt/pin input controls. In the first run, four Unreal workflow cases stopped at fake UBT platform discovery under the long default sandbox temp path. All four passed with a fresh, shorter pytest base directory. |
| Retained historical Editor ZIP | The independent verifier passed on all 43,600 members, including the HarborGame, HarborGameEditor and HarborSignals module set, matching module BuildIds, version stamps, embedded Python lifecycle helper and symbol exclusions. The 5,069,546,622-byte ZIP SHA-256 is `0ff4b88752de56cdad7d49563a437eebae44c989021e1fe3b59c63b1d30e26b1`. Receipt SHA-256 is `8c4d53f86d13510d26a89e3cd15fde272992d7c76189dea3355ef9a431eb8202`. This reran the archive verifier over the Milestone 6 producer bytes. |
| Retained historical UGS application ZIPs | For the stock, upgrade and rollback payloads, the producer ZIP and retained live export matched their preview and live receipt lengths, hashes, input identities and source changes. Preview and live receipts had different channel identities. Retained preview readbacks matched for all three payloads. Retained live reader copies also matched for upgrade and rollback. Each payload had 353 CRC-checked entries with symbol file extensions excluded. SHA-256 in stock, upgrade and rollback order is `c9c4d5b3020d325fd07097d0fa560036ad650d169167bfb30754e18836e073fb`, `dc780fe72816ba286dc774f99174d81621b2acb6cfb54c056b59754e777b63fa`, and `856e91c0a9980be9a5a55ffb1a73e155968223e0c916acf1f61bdffbb5530252`. [Original artist results](ugs-artist-workflow-acceptance.md) |

The test files are unchanged between the selected candidate and the evidence base. Run the offline checks with the verified binary and private receipt path. Use a newly allocated short scratch directory for `$testScratch`.

~~~powershell
$env:DARKHEPHY_BINARY = $candidateExe
python -m pytest -q -p no:cacheprovider --basetemp $testScratch `
  python/tests/provisioning/test_perforce_publication.py `
  python/tests/cli/test_engine_conformance.py `
  -k 'perforce_publication_definition or perforce_publication_rejects_ambiguous_effects or ugs_config_cli or ugs_update_selects_resume or ugs_resume_pair'

$env:DARKHEPHY_UGS_RECEIPT = $retainedEditorReceipt
$env:DARKHEPHY_UGS_MODULES = 'HarborGame HarborGameEditor HarborSignals'
python -m pytest -q -p no:cacheprovider python/tests/artifacts/test_verified_zip.py -k ugs_editor_bundle
~~~

For historical application verification, use the original `ugs-update.json` and its preview and live `receipt.json` files. Match `ugs_source_changelist`, `inputs_sha256`, size and ZIP SHA-256 across the receipts, check differing channel identities, then measure every retained producer and reader ZIP independently. Run `ZipFile.testzip()` over one measured copy per payload and inspect its 353 names for symbol file extensions and case-folded duplicates.

## Live evidence still required

| Gate | Evidence to capture on the approved QA worker |
| --- | --- |
| Source and Engine | After read-only role checks, record clean source workspace state, exact submitted project and stream snapshots, separate Editor code CL, and client and Engine import evidence from candidate `doctor` and `plan --json`. Match the complete synced Engine set to the independently pinned manifest. Record build-machine and Engine fingerprints and actual free space before starting a large build. |
| Editor producer and distribution | On reviewed content-only source bytes, prove the project or snapshot CL can advance while the same Editor code CL and submitted ZIP revision are reused. On reviewed changed C++ bytes, capture the new code CL and candidate build and ZIP verification. Run the approved exact Editor-path publication, repeat at the same version, then exercise publish-only continuation with the original candidate receipt and its independent pin. Preserve before and after client scope and archive heads. Compare each resulting receipt with the exact `p4 filelog` revision and `p4 print` bytes from the independent role. [Editor bundles](ugs-editor-bundles.md) · [Receipt continuation](ugs-perforce-publication.md#resume-from-verified-producer-output) |
| App producer and channels | Validate both Launcher channel choices and the two Editor discovery INI forms with stock UGS. With the reviewed overlay and its pin, build and publish the preview upgrade, independently read the exact preview revision, and promote the same verified payload with the approved live grant. Capture the installed application version and executable hashes after the update. Repeat the flow with the reviewed rollback snapshot at a newer source CL. Check channel decisions, exact-path scope, independent digests and restored publisher form. [Launcher bootstrap](ugs-perforce-publication.md#bootstrap-the-stock-ue59-launcher) |
| Stock artist | Capture the authorized read-only client's original form, have set and isolated installation baseline. Install through stock UGS and sync the precompiled Editor. Record content-only reuse, changed-code install and historical compatible selection. Compare installed payload files, version metadata and module BuildIds against the independently read ZIP. Launch the Editor and the designated map, run the embedded Python lifecycle smoke, check symbol exclusion and confirm the process trace contains no local C++ build. Verify restoration of the approved artist session and workspace state. [Artist workflow baseline](ugs-artist-workflow-acceptance.md) |

Keep exact depot paths, forms, role and scope snapshots, submitted changelists, command and exit records, artifact receipts, byte-level readbacks and GUI logs in protected qualification storage. The release record needs the redacted outcome and evidence reference for each live gate before D02-05 can close. [ADP-06 handoff](milestone-7-adp06-ugs.md)
