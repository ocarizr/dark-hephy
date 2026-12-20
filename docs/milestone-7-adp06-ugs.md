# Milestone 7 Phase D handoff

ADP-06 isolates the Editor and application delivery paths in the UGS static library. The Editor workflow
retains archive naming and separate source and code changelist evidence. Application updates retain
Release.zip and UnstableRelease.zip and independent history for each path. The scoped publisher still
revalidates the grant and submitted bytes for both workflows.

## Evidence

| Scope | Evidence |
| --- | --- |
| Historical live qualification | Milestone 6 recorded a compiler-free artist installing a precompiled Editor, reusing it for a content-only change, installing a changed-code Editor, and historically selecting the earlier compatible Editor. An application upgrade and rollback passed through preview and live. The corrected Editor included embedded Python and excluded symbols. [Artist qualification](ugs-artist-workflow-acceptance.md) and [Milestone 6 acceptance](milestone-6-acceptance.md) |
| Retained Editor evidence | The read-only ZIP check compares the corrected producer receipt with its 43,600-member archive, including the embedded Python scripts and symbol exclusions. The production files remain in operator storage. |
| Retained application evidence | Read-only checks matched each retained preview and live ZIP to the producer and publication receipt digests. The upgrade and rollback were recorded at application code CL 14 and 19, with distinct preview and live channel identities. |
| Controlled UGS scenarios | MSTest fixtures inject source, engine and publication ports. They cover content-only Editor reuse, denial on changed code or workspace collision, same-channel application replay, preview-to-live promotion, and denial for wrong channels, changed inputs, tampering, and downgrades. Cancellation leaves no committed publication receipt. |
| Public configuration and qualification reporting | CLI tests exercise legacy and modern proposals, identical-output replay, conflicting-output rejection, and rejection of a non-exact depot path. ENG-04 compares 0.6.18 and 0.6.19. ENG-05 still reports opt-in Perforce cases as skipped when unrequested. |

## Live reruns for DIST-02

- Exercise the changed Editor producer, ZIP exporter and retained receipt verifier on the pinned Windows
  engine and qualified project. Confirm content-only reuse, changed-code build, exact-path publication,
  same-version replay, independent readback and publish-only continuation.
- On the stock UGS artist profile, discover both INI forms and install the corrected Editor. Confirm game,
  Editor and plugin modules, tools, embedded Python and symbol exclusion. Verify historical Editor selection
  in UGS and downgrade denial in the publisher.
- Exercise the changed application producer and retained ZIP promotion. Verify preview and live grants,
  independent channel state, readbacks and publish-only continuation. Publish a reviewed rollback at a
  newer source changelist and confirm stock launcher installation and the compatible Editor launch.

Live Unreal builds, server publication and stock UGS artist actions remain DIST-02 qualification work.
