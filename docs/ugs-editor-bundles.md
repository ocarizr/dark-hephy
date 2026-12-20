# UnrealGameSync editor bundles

A format 2 pipeline can produce a Windows x64 Development Editor archive for a native Unreal project. The [Harbor pipeline](../examples/ci/p4-qualification/EditorBundle.dh) selects the project's Editor and Game targets. The bundle consumes the preceding Editor build in the same run. It stages files relative to the Perforce stream root and writes a verified ZIP64 archive. The optional literal name is the stable filename stem. An omitted name defaults to the project descriptor stem followed by `-Editor`.

Use the pinned UE 5.9 Perforce import and a clean stream client with access to the complete producer snapshot. Configure the worker as described in the [Perforce source identity guide](perforce-source.md). Keep both the pipeline file and run output outside the client. In the command below, supply the project path as an absolute parameter or place the definition alongside a path that resolves to the synced project.

~~~powershell
darkhephy check --file EditorBundle.dh
darkhephy plan artists --file EditorBundle.dh --input "harbor_project=D:/Perforce/ExampleStream/HarborGame/HarborGame.uproject" --engine D:/Perforce/ExampleStream --json
darkhephy run artists --file EditorBundle.dh --input "harbor_project=D:/Perforce/ExampleStream/HarborGame/HarborGame.uproject" --engine D:/Perforce/ExampleStream --out D:/BuildScratch/HarborUGS
~~~

The worker needs the UE source recipe's Windows build prerequisites, access to Epic GitDependencies and NuGet, and scratch for a source copy, dependencies, native build intermediates, stage and stored ZIP. The Editor build materializes its own copy and prepares dependencies there. An operator can set Epic's `UE_GITDEPS` to a dedicated writable pack cache outside the source and build checkouts. GitDependencies verifies the unpacked files against the pinned manifests. UAT BuildGraph stamps the verified code CL into Unreal version files before UBT compiles. Source verification applies to the original Perforce client. The run retains its isolated working copy and private build logs.

## Archive layout

| Scope | Contents |
| --- | --- |
| Editor | UnrealEditor, target receipts, version, module and native class manifests, engine and project modules and enabled plugins |
| Game | The project's Development Game target and receipt. Runtime project modules used by the Editor come from the Editor build. |
| Tools | ShaderCompileWorker and XGEControlWorker, UnrealLightmass and Swarm, InterchangeWorker, UnrealPak, Unreal Insights and its Trace Server, CrashReportClient and CrashReportClientEditor, Zen, and AutomationTool with its bundled .NET runtime |
| Runtime | UBT receipt dependencies including standalone tool shaders, engine runtime content and content for enabled plugins, the bundled Python runtime for Editor scripting, project target information and the UGS precompiled marker |

GitDependencies supplies Swarm, the Trace Server and Zen for the pinned engine. UBT compiles the remaining native tools with the editor's code CL.

The archive excludes debugging symbols including stripped PDBs, symbol stores, caches and source. Windows runtime prerequisites such as the Visual C++ redistributable belong to the consumer workstation. Perforce supplies project descriptors, assets, and tracked engine runtime files such as editor shaders and Python version helpers. The producer leaves identical synced runtime files to Perforce so UGS can extract into a read-only client. It verifies the pinned build copy before exporting the payload. UGS excludes the tracked `Build.version` during sync and uses the stamped version from the archive. Keep the archive and receipt within the entitled audience. [Epic's UGS precompiled binaries guide](https://dev.epicgames.com/community/learning/knowledge-base/dPXe/unreal-engine-ugs-precompiled-binaries-guide)

The result is `exports/Editor.zip` in the bundle step directory with `editor-bundle.json` beside the export directory. The plan reports the code CL on the bound Editor build. The sidecar records SHA-256 and size for the archive and every member, the qualified Editor target, Epic import provenance, project CL, stream snapshot CL and editor code CL.

Set `DARKHEPHY_UGS_RECEIPT` to the sidecar and run `python -m pytest python/tests/artifacts/test_verified_zip.py -k ugs_editor_bundle` to independently read the ZIP, hash every member and verify version metadata, tools and module BuildIds. Use `DARKHEPHY_UGS_MODULES` for a space-separated list of project and plugin modules that must be present.

## Version and reuse

Use the UGS **Sync All Projects** scope for this producer mode. Dark Hephy uses UE 5.9's default code extensions across the complete stream and bounds the query by the verified synced snapshot. The producer accepts checked-in archive discovery settings and UE 5.9's fast modular versioning. It requires the default code classification and versioning to the last code change. Set `DARKHEPHY_P4_UGS_CHANGE` to a submitted stream change when deletions make the snapshot newer than the highest surviving have revision. A verified older snapshot yields its own code version. Engine files must still match the pinned import exactly.

Game naming continues to use the synced project `$changelist`. Changes to C++ in the game, plugin or engine source, and C# build rules and tools qualify as code changes. Blueprint or texture `.uasset` changes advance the project snapshot while preserving the editor code CL. The Perforce publisher uses verified archive comparison to retain an existing ZIP with the same code CL if its build inputs and channel identity agree. [Perforce publication](ugs-perforce-publication.md) A missing initial ZIP needs an upload. Mismatched inputs at the same code CL or an attempted downgrade are errors.

For operator qualification, use the stable depot ZIP path in the selected project's UGS `ZippedBinariesPath` and begin the submission description with `[CL <code CL>]`. Select **Sync Precompiled Binaries** in UGS, sync through the GUI and launch the editor from that workspace. Keep test submissions on a private qualification channel. [Epic's UGS filter configuration](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-game-sync-filters-for-unreal-engine)
