# Publish UnrealGameSync products to Perforce

The [Editor publication pipeline](../examples/ci/p4-qualification/PublishEditor.dh) adds publication to the existing Windows Development Editor bundle. Point the project's `ZippedBinariesPath` at the exact stable depot ZIP. The ZIP filename must match the bundle name. The publisher starts its description with `[CL <editor code CL>]` so UGS can correlate the ZIP with compatible source. The project's verified source changelist and the resulting Perforce submit changelist remain separate.

The [UGS application pipeline](../examples/ci/p4-qualification/UgsUpdates.dh) has its own source qualification and build. It needs no game project. The store path is the launcher depot base. Select `live` for `Release.zip` or `preview` for `UnstableRelease.zip`. Use separate publisher rights for the matching live and preview archives. An existing publisher and client can be reused for other reviewed ZIPs when the operator grants and Perforce mapping permit the selected exact path. The same pipeline can export a verified ZIP without publishing by omitting the publish step.

## Operator grant

Use the [Perforce source binding](perforce-source.md) for a clean read-only source client. Keep the run output, definition, publisher client and ticket files outside the source client. Start the worker with these additional settings. A definition declares only the desired depot path.

| Launch setting | Operator value |
| --- | --- |
| `DARKHEPHY_P4_PUBLISH_PATH` | Exact depot ZIP, including the channel filename for an application update |
| `DARKHEPHY_P4_PUBLISH_PORT` | Explicit TLS endpoint or trusted TCP loopback endpoint |
| `DARKHEPHY_P4_PUBLISH_USER` | Dedicated publisher identity with server-side write access to the exact granted ZIP |
| `DARKHEPHY_P4_PUBLISH_CLIENT` | Existing client owned by the publisher, locked and bound to the worker's host |
| `DARKHEPHY_P4_PUBLISH_ROOT` | Absolute dedicated local directory for that client |
| `DARKHEPHY_P4_PUBLISH_TICKETS` | Separate absolute protected ticket file |
| `DARKHEPHY_P4_PUBLISH_ADDITIONAL_PATHS` | Optional list of the publisher's other reviewed exact ZIP paths, separated by semicolons |
| `DARKHEPHY_P4_PUBLISH_MIGRATION` | Optional reviewed legacy head pin in the form `revision:sha256:codeCL` |

For a classic local depot, set the client View to a single depot-to-client line, for example `//Builds/Tools/UnrealGameSync/UnstableRelease.zip //preview-publisher/UnstableRelease.zip`. Set `Host`, use `locked` with `noallwrite`, and use the Client's absolute `Root`. A stream depot requires a stream client on the archive's stream. Dark Hephy accepts its direct stream mapping and checks that the publisher's effective open and write protections are restricted to the selected archive and any additional operator-reviewed ZIP paths. The matching live and preview paths require separate rights. A locked client with a Perforce `LimitView` containing exactly the granted archive can reuse a publisher identity with other exact ZIP rights without mapping those other archives. Use distinct source and publisher identities. Give readers `read` access to their selected ZIP. Preserve historical revisions with byte-preserving binary storage. The publisher opens the file as `binary+Fl` for full-file storage and exclusive opens. Budget one local staged copy and one temporary readback in addition to the producer output. Keep the local publisher client and run outputs private.

The publisher measures the exact remote revision and compares it with the previous submit description from the configured publisher and client. If the code CL and build inputs agree, it reuses that revision even if a rebuilt ZIP has different bytes or the project has a newer content CL. A higher code CL advances the ZIP. A lower code CL, another channel identity, changed inputs at the same code CL, and mismatched remote bytes fail. To migrate an unverified legacy head, review its exact revision and SHA-256 and determine its code CL independently. Set the migration grant for one launch with a newer verified candidate. Clear it after confirming the new receipt.

Each transaction stages only the granted ZIP. It uses an exclusive open and ordinary Perforce submit, and verifies submitted bytes using the specific depot revision before writing the receipt. After a transport interruption, rerun against the same reviewed inputs. A successfully submitted head is reused once readback confirms it. An existing numbered pending change is eligible for retry when its owner, client, source version, build inputs, single file and base revision match, and the staged bytes match the pending description. A retry can finish that staged upload even if the current build produced different ZIP bytes. Preserve any other pending change for operator review. If an older manual default open remains, have the operator inspect that dedicated client before rerunning. Leave unrelated pending changes in place.

## Build the standalone application

Use a standard Windows x64 worker. The pinned 5.9 Engine import remains the baseline. Set `DARKHEPHY_P4_UGS_SOURCE=stock` for the pinned UGS code, or set it to an approved top-level directory in the same source stream for studio development. For example, `StudioUGS/UnrealGameSync/SettingsWindow.cs` overlays `Engine/Source/Programs/UnrealGameSync/UnrealGameSync/SettingsWindow.cs` inside the isolated build copy. The studio directory contains reviewed replacement or added files with byte-preserving Perforce types. Delete a replacement from the overlay to restore the original pinned file. Keep the source client clean and sync the overlay through its latest submitted change. Dark Hephy derives the UGS-specific CL from that subtree and keeps the Engine import, project and archive submission identities separate. Game and content submissions outside the UGS overlay leave its app version unchanged.

Set `DARKHEPHY_P4_UGS_SOURCE_SHA256` for a studio overlay. Compute the pin over the reviewed submitted file inventory in ordinal depot path order. Use one row per file containing lowercase SHA-256, a tab, the path relative to the overlay with forward slashes, and LF, including the final LF. Use UTF-8 without BOM. The pin authorizes the overlay to execute as part of MSBuild. Review project files, targets, references and code before updating it.

Set `UE_GITDEPS` to an operator-approved pack cache outside both checkouts to reuse pinned dependency packs. The attested Epic GitDependencies inventory restores the three root MSBuild files and the bundled SDK in the private build copy. The worker also needs access to the approved NuGet feeds. Use a short external scratch path and budget the full pinned source copy, dependencies, .NET builds and ZIP.

The pipeline uses the pinned SDK and the Win64 self-contained publish commands from UE5.9's build recipe. It publishes the CLI as Release and the GUI as ReleaseAutoUpdate, and verifies both entry points and their runtime layout before exporting. The informational version uses the escaped Perforce stream and verified UGS code CL. The ZIP excludes symbol files, source, logs and caches. Run reports contain the UGS source CL, build-input identity and verified ZIP digest.

~~~powershell
darkhephy check --file UgsUpdates.dh
darkhephy plan publish_preview --file UgsUpdates.dh --json
darkhephy run build_preview --file UgsUpdates.dh --engine D:/P4/Studio --out D:/Scratch/UGS-001
darkhephy run publish_preview --file UgsUpdates.dh --engine D:/P4/Studio --out D:/Scratch/UGS-002
~~~

Grant the preview publisher for the last command. Use a fresh output directory on each run. For rollback, submit a new reviewed overlay change that restores the known-good sources. Verify and repin that snapshot, publish it to preview, then publish the same approved inputs with the live grant. The newer source CL retains a version trail while restoring the previous application behavior.

## Bootstrap the stock UE5.9 launcher

1. Publish the first live archive and give the intended reader access. Give preview readers access to the preview ZIP after that channel has its first archive.
2. Install a trusted stock UE5.9 launcher, or verify the initial live ZIP against the build receipt and extract it to a persistent bootstrap directory outside the launcher-managed application cache. Start its `UnrealGameSync.exe` with `-Settings` or hold Shift while starting it.
3. Set the update source to Perforce and enter the endpoint and user for the reader. Enter the depot base (for example, `//Builds/Tools/UnrealGameSync`) with no ZIP filename or trailing slash. Select Preview Build to opt in to preview. An empty preview channel needs its own first publication.
4. Launch UGS. It queries the newest submitted changelist for the selected ZIP, extracts it into its managed application folder, records that submit CL and launches the GUI. A later submission on the selected path triggers the stock update workflow. Inspect the launcher log and recorded sync version when qualifying a channel. [Epic UE5.9 menu reference](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-game-sync-menu-reference-for-unreal-engine) · [Epic UE5.9 troubleshooting](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-game-sync-troubleshooting)
