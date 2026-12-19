# Publish UnrealGameSync products to Perforce

Use the [CI producer and publisher handoff](ci.md#separate-source-and-artist-delivery-jobs) to preserve verified evidence between job identities. The [Milestone 6 acceptance matrix](milestone-6-acceptance.md) records independent archive readback, a stock UGS install, and separate Editor and application version changes.

The [Editor publication pipeline](../examples/ci/p4-qualification/PublishEditor.dh) adds publication to the existing Windows Development Editor bundle. The ZIP filename must match the bundle name. The publisher starts its description with `[CL <editor code CL>]` so UGS can correlate the ZIP with compatible source. The project's verified source changelist and the resulting Perforce submit changelist remain separate.

The [UGS application pipeline](../examples/ci/p4-qualification/UgsUpdates.dh) has its own source qualification and build. It needs no game project. The store path is the launcher depot base. Select `live` for `Release.zip` or `preview` for `UnstableRelease.zip`. Use separate publisher rights for the matching live and preview archives. An existing publisher and client can be reused for other reviewed ZIPs when the operator grants and Perforce mapping permit the selected exact path. The same pipeline can export a verified ZIP without publishing by omitting the publish step.

## Configure Editor archive discovery

For a selected `.uproject`, UGS looks for `Build/UnrealGameSync.ini` beneath the project directory. Use the exact project identifier UGS derives from the stream and project location. Use the stable archive depot path without a revision suffix. Review other UGS INI layers in the Engine, platform and restricted directories for overlapping project or wildcard archive entries before submitting. The command checks the input file it receives.

~~~powershell
$project = '//Depot/Main/Game/Game.uproject'
$editor = '//Depot/Binaries/Editor.zip'
darkhephy ugs-config --depot-project $project --editor-archive $editor

$current = 'D:/Studio/Main/Game/Build/UnrealGameSync.ini'
$proposed = 'D:/Scratch/UnrealGameSync.ini'
darkhephy ugs-config --config $current --depot-project $project --editor-archive $editor --out $proposed
git diff --no-index -- $current $proposed
~~~

Omit `--config` when creating the first file. The command previews the complete proposed text on standard output by default. `--out` writes to a new path and accepts a byte-identical existing proposal on retry. Use `--modern` to generate `+Archives=(Name="Editor", Type="Editor", DepotPath="…")` for a new binding. An existing correct legacy or modern entry is preserved. Resolve duplicate, conflicting or misplaced Editor entries in the reviewed input before retrying.

Publish the verified Editor ZIP before exposing the config to consumers. Have the source operator review and submit the project INI as a separate source change. Test with the intended read-only role using Sync All Projects and Sync Precompiled Binaries. In UGS, check that the Editor archive is offered for the corresponding code CL. With `p4 filelog -l`, compare the exact revision and its description with the CI publication receipt, then print that revision and verify SHA-256 and the file inventory independently. A config-only change can advance the stream snapshot while retaining the same compatible Editor code CL. [Epic UE5.9 precompiled binaries guide](https://dev.epicgames.com/documentation/unreal-engine/using-precompiled-binaries-in-unreal-game-sync-for-unreal-engine?lang=en-US)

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
| `DARKHEPHY_P4_PUBLISH_MIGRATION` | Optional reviewed legacy head pin in the form `revision:sha256:codeCL`, or `revision:sha256:placeholder` for a reviewed unversioned Editor placeholder |

For a classic local depot, set the client View to a single depot-to-client line, for example `//Builds/Tools/UnrealGameSync/UnstableRelease.zip //preview-publisher/UnstableRelease.zip`. Set `Host`, use `locked` with `noallwrite`, and use the Client's absolute `Root`. A stream depot requires a stream client on the archive's stream. Dark Hephy accepts its direct stream mapping and checks that the publisher's effective open and write protections are restricted to the selected archive and any additional operator-reviewed ZIP paths. The matching live and preview paths require separate rights. A locked client with a Perforce `LimitView` containing exactly the granted archive can reuse a publisher identity with other exact ZIP rights without mapping those other archives. Use distinct source and publisher identities. Give readers `read` access to their selected ZIP. Preserve historical revisions with byte-preserving binary storage. The publisher opens the file as `binary+Fl` for full-file storage and exclusive opens. Budget one local staged copy and one temporary readback in addition to the producer output. Keep the local publisher client and run outputs private.

The publisher measures the exact remote revision and compares it with the previous submit description from the configured publisher and client. If the code CL and build inputs agree, it reuses that revision even if a rebuilt ZIP has different bytes or the project has a newer content CL. A higher code CL advances the ZIP. A lower code CL, another channel identity, changed inputs at the same code CL, and mismatched remote bytes fail. To migrate an unverified legacy head, review its exact revision and SHA-256 and determine its code CL independently. Set the migration grant for one launch with a newer verified candidate. Clear it after confirming the new receipt.

Each transaction stages only the granted ZIP. It uses an exclusive open and ordinary Perforce submit, and verifies submitted bytes using the specific depot revision before writing the receipt. After a transport interruption, rerun against the same reviewed inputs. A successfully submitted head is reused once readback confirms it. An existing numbered pending change is eligible for retry when its owner, client, source version, build inputs, single file and base revision match, and the staged bytes match the pending description. A retry can finish that staged upload even if the current build produced different ZIP bytes. Preserve any other pending change for operator review. If an older manual default open remains, have the operator inspect that dedicated client before rerunning. Leave unrelated pending changes in place.

For a documented test placeholder with no code provenance, inspect the original submit, exact revision bytes and member list before approving `revision:sha256:placeholder`. The publisher rejects this grant for a head carrying a UGS code CL or a Dark Hephy version marker. Keep the historical revision and clear the grant after verified readback.

## Resume from verified producer output

Keep the producer receipt and its ZIP together in protected storage. Capture a separate SHA-256 pin from the trusted producer output when accepting the build. Review the original production evidence, especially for older receipts recovered after an interrupted run. Only pin a receipt from a producer that verified the source, target receipts, runtime tools, modules, version and symbol exclusions.

~~~powershell
$env:DARKHEPHY_UGS_RESUME_RECEIPT = 'D:\Retained\Editor\step-2\editor-bundle.json'
$env:DARKHEPHY_UGS_RESUME_SHA256 = $approvedReceiptSha256
darkhephy run publish_editor --file PublishEditor.dh --engine D:/Studio/Main --out D:/Scratch/Editor-retry
~~~

The run verifies the clean source binding, receipt pin, import, build inputs, Editor code CL, project target and archive inventory against the retained output. The fresh run saves the receipt and reuse evidence. Keep the ZIP in the retained `exports` directory through publication. A mismatch stops the run for review. Clear both environment settings before starting a new build.

Application reuse takes the original `ugs-update.json`, its `exports` ZIP and its sibling `payload` directory. It checks the verified UGS source and both self-contained entry points, then validates the retained ZIP against the measured payload and pinned receipt. A preview-to-live promotion exports the verified payload under the live filename and still needs the live grant. Same-channel retries use the retained ZIP directly. Both resume paths keep run logs separate from the reusable build products. Budget publication scratch as described above, plus one application ZIP export for a promotion.

## Build the standalone application

Use a standard Windows x64 worker. The pinned 5.9 Engine import remains the baseline. Set `DARKHEPHY_P4_UGS_SOURCE=stock` for the pinned UGS code, or set it to an approved top-level directory in the same source stream for studio development. For example, `StudioUGS/UnrealGameSync/SettingsWindow.cs` overlays `Engine/Source/Programs/UnrealGameSync/UnrealGameSync/SettingsWindow.cs` inside the isolated build copy. The studio directory contains reviewed replacement or added files with byte-preserving Perforce types. Delete a replacement from the overlay to restore the original pinned file. Keep the source client clean and sync the overlay through its latest submitted change. Dark Hephy derives the UGS-specific CL from that subtree and keeps the Engine import, project and archive submission identities separate. Game and content submissions outside the UGS overlay leave its app version unchanged.

Set `DARKHEPHY_P4_UGS_SOURCE_SHA256` for a studio overlay. Compute the pin over the reviewed submitted file inventory in ordinal depot path order. Use one row per file containing lowercase SHA-256, a tab, the path relative to the overlay with forward slashes, and LF, including the final LF. Use UTF-8 without BOM. A submitted deletion of the last overlay file uses the SHA-256 of empty bytes and restores stock source. The pin authorizes the overlay to execute as part of MSBuild. Review project files, targets, references and code before updating it.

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
