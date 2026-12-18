# Milestone 6 Phase D artist workflow qualification

UGS-04 exercised the UE 5.9.0 UnrealGameSync artist workflow on an isolated Windows profile with read-only Perforce access. Dark Hephy 0.5.16 provided the production verification and publishing baseline. The protected qualification record contains the exact depot revisions, version stamps, BuildIds, hashes and diagnostic logs.

## Prior qualification

| Gate | Status | Evidence carried forward |
| --- | --- | --- |
| P4-01 private Perforce infrastructure | PASS | Separate source, publication and reader grants, stable binary history, archive readback, and checkpoint and reconnect exercises. |
| P4-02 source identity and Engine import | PASS | Pinned Perforce import attestation and clean source identity for the Editor and application producers. |
| UGS-01 Editor production | PASS | Production verification of the original Editor bundle, including inventory, auxiliary tools, modules and version. |
| UGS-02 Perforce publication | PASS | Published application preview with independent byte readback. |
| UGS-03 Editor discovery and launcher baseline | PASS | Stock UGS discovered the compatible Editor and the artist read back all 43,531 bundle entries. The live and preview launcher channels both served the same application version. |

## UGS-04 live acceptance matrix

| Gate | Status | Observed result |
| --- | --- | --- |
| Artist isolation and installation | PASS | The standard Windows profile began with an empty project workspace and UGS installation cache. The isolation probe found no usable C++ compiler, Windows SDK or read access to the protected server and producer files. The stock launcher installed the application from live Perforce, and its running version and installed file hashes matched the verified stock baseline. |
| Fresh precompiled Editor sync | PASS | Stock UGS synced 226,526 project files, including UGS configuration, with **Sync All Projects** and **Sync Precompiled Binaries** enabled. It downloaded and freshly extracted the matching Editor archive. Engine, project and plugin module manifests shared one BuildId. |
| Content-only sync and Editor reuse | PASS | UGS transferred exactly the new map and material, whose bytes matched independent artist readback. It skipped a second archive download. Ten sampled binaries and manifests kept their hashes and timestamps. The workspace changelist advanced while the compatible Editor code changelist stayed the same. |
| Baseline Editor, map and Play in Editor | PASS | The GUI launched the precompiled Editor, which loaded the project runtime, Editor and plugin modules and opened the representative map with zero map-check errors or warnings. Play in Editor started a local server and tore down the play world cleanly. Process and sync records showed shader workers and SDK inventory, with zero native compiler or linker launches and no missing-module prompt observed. |
| Artist tools and profiling | FAIL | Shader workers and standalone Unreal Insights ran. Standalone Insights connected to the local trace store. In separate Editor launches, Timing Insights and Render Resource Viewer each terminated the Editor on a shared-pointer validity assertion. The reduced stacks identify TraceInsights and TreeMap/RenderResourceViewer, respectively. Embedded Python disabled itself because the pinned Perforce snapshot lacked the content lifecycle helper. |
| Updated Editor code | PASS | A one-file C++ startup marker produced a second compatible Editor build. Nine UnrealBuildTool action exports confirmed reuse of existing Engine objects before the incremental production build. Production verification and an independent test checked all 43,531 archive entries. Dark Hephy published the verified bytes as a new revision and the artist read them back. Stock UGS extracted the updated archive, launched the new BuildId and loaded the three matching project and plugin modules. The new runtime marker, map check and Play in Editor all passed. |
| Historical Editor rollback | PASS | With the same installed UGS app, a full GUI sync to the earlier project change restored the original archive revision and compatible code changelist. The historical UGS configuration and map matched their original hashes. The Editor started with the original BuildId and module hashes, the newer startup marker was absent, and the map check returned zero errors or warnings. |
| Installed UGS application upgrade | PASS | A reviewed resource overlay produced a distinct stamped app. Dark Hephy published its 353-entry archive to preview and promoted the identical bytes to live. Artist readback matched both channels. The stock launcher detected the live change and installed it. The running version and installed executable and managed DLL hashes changed and matched the promoted build. The new application synced a compatible project change and launched the original Editor build and map. |
| Installed UGS application rollback | PASS | A reviewed change removed the overlay and produced a newer, separately stamped build with the stock resource restored. Its exact bytes passed preview readback and live promotion. The stock launcher automatically installed it. The running process and both installed hashes matched the rollback candidate, and its managed DLL lacked the qualification resource. The app discovered compatible Editor history, synced a project change and launched the original Editor and map with the same BuildId and module hashes. |

The two version checks used independent changes. The Editor update and historical sync ran under the same overlay application. The installed application changes were verified against the original compatible Editor. The producer reused the prepared Editor and UGS source trees through scoped qualification continuations, with Perforce source attestation and the production payload verifiers. The published artifacts went through the released Dark Hephy publication workflow.

## Phase D disposition

**FAIL.** The Editor sync, launch, update and historical rollback paths passed. Gate 1 failed the artist-tool checks. Gate 2 passed the installed UGS application upgrade and rollback. The deployed tool paths above reproduced two in-Editor crashes and an embedded Python startup failure. The causes of the two assertions remain open. Full signoff requires correction and a repeat of those artist-tool checks on a freshly synced, compiler-free workspace.

The publisher form, Perforce protections, original artist client and exact prior have list were verified after restoration. The temporary test ticket and launcher settings were removed. The depot retains both compatible Editor archives and all three application versions.

Production workflow references are available in [Perforce source verification](perforce-source.md), [Editor bundles](ugs-editor-bundles.md), and [Perforce publication](ugs-perforce-publication.md).
