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
| Artist tools and profiling in the original bundle | FAIL | Shader workers and standalone Unreal Insights ran. Standalone Insights connected to the local trace store. In separate Editor launches, Timing Insights and Render Resource Viewer each terminated the Editor on a shared-pointer validity assertion. The reduced stacks identify TraceInsights and TreeMap/RenderResourceViewer, respectively. Embedded Python disabled itself because the original bundle omitted the content lifecycle helper. The corrected bundle was verified in the follow-up below. |
| Updated Editor code | PASS | A one-file C++ startup marker produced a second compatible Editor build. Nine UnrealBuildTool action exports confirmed reuse of existing Engine objects before the incremental production build. Production verification and an independent test checked all 43,531 archive entries. Dark Hephy published the verified bytes as a new revision and the artist read them back. Stock UGS extracted the updated archive, launched the new BuildId and loaded the three matching project and plugin modules. The new runtime marker, map check and Play in Editor all passed. |
| Historical Editor rollback | PASS | With the same installed UGS app, a full GUI sync to the earlier project change restored the original archive revision and compatible code changelist. The historical UGS configuration and map matched their original hashes. The Editor started with the original BuildId and module hashes, the newer startup marker was absent, and the map check returned zero errors or warnings. |
| Installed UGS application upgrade | PASS | A reviewed resource overlay produced a distinct stamped app. Dark Hephy published its 353-entry archive to preview and promoted the identical bytes to live. Artist readback matched both channels. The stock launcher detected the live change and installed it. The running version and installed executable and managed DLL hashes changed and matched the promoted build. The new application synced a compatible project change and launched the original Editor build and map. |
| Installed UGS application rollback | PASS | A reviewed change removed the overlay and produced a newer, separately stamped build with the stock resource restored. Its exact bytes passed preview readback and live promotion. The stock launcher automatically installed it. The running process and both installed hashes matched the rollback candidate, and its managed DLL lacked the qualification resource. The app discovered compatible Editor history, synced a project change and launched the original Editor and map with the same BuildId and module hashes. |
| Embedded Python in the corrected bundle | PASS | Stock UGS installed the corrected Editor under the read-only artist profile. The installed Editor initialized Python 3.13.17 and ran the same smoke script as the local producer. |

The two version checks used independent changes. The Editor update and historical sync ran under the same overlay application. The installed application changes were verified against the original compatible Editor. The producer reused the prepared Editor and UGS source trees through scoped qualification continuations, with Perforce source attestation and the production payload verifiers. The published artifacts went through the released Dark Hephy publication workflow.

## Phase D disposition

**PASS for Dark Hephy delivery.** The Editor sync, content-only reuse, compatible Editor update and historical rollback passed. The installed UGS application upgrade and rollback passed independently.

The original bundle omitted an enabled Python plugin dependency that was present in the local producer. Dark Hephy 0.5.17 packages the pinned plugin scripts and checks for the lifecycle helper when the plugin is enabled. The production verifier and an independent archive test checked 43,600 entries. All 2,839 packaged executables and libraries, including the Editor, game and tools, and all 69 Python plugin scripts matched the producer's files byte for byte.

The read-only artist workspace had no installed project binaries after the source-only sync. Stock UGS discovered the corrected archive in Perforce and freshly extracted it. Independent readback matched the producer ZIP. All 43,600 installed payload files matched the verified ZIP byte for byte, including the version metadata. The installed Editor's BuildId and code changelist matched the producer, and the process trace recorded zero local C++ build tools. The same embedded Python smoke test passed in the local producer and in the Editor launched by UGS. It loaded the lifecycle helper from the local Engine directory and accessed the qualification map world.

Timing Insights and Render Resource Viewer reproduced their assertions on the local producer. Python also reported the same two Sequencer Scripting startup diagnostics in both environments while the smoke test passed. Those Engine issues remain open. Dark Hephy's qualification covers build output, runtime dependencies, versioning, publication and stock UGS installation. The qualification preserved the Engine sources and historical depot revisions.

The publisher form was verified after restoration.

Production workflow references are available in [Perforce source verification](perforce-source.md), [Editor bundles](ugs-editor-bundles.md), and [Perforce publication](ugs-perforce-publication.md).
