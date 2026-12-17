# Milestone 6 Phase C content qualification

QUAL-05 exercised the merged format 2 content policies on native HarborGame Win64 x64 Game packages. The Release CLI was built from commit `1af257d538dcf3be0014988fed04b4d005321e31` with MSVC v145 `14.51.36231` and Windows SDK `10.0.26100.0`. It reported Dark Hephy `0.5.12` and measured SHA-256 `d388cf58887651115cdb7a1aeadb60b51777a1ae4103c39b89767515c0b2a962`.

## Live package matrix

| Engine | Staged container | QA Development | Production on the same IDs | Clean Shipping | Missing scene |
| --- | --- | --- | --- | --- | --- |
| Launcher | Pak, `HarborGame-Windows.pak` | Exit 0, 140 IDs, 12 warnings, 1 explained extra | Exit 1, 6 blocks, 1 warning, no export or publish | Exit 0, 133 IDs, 0 findings | Exit 1, incomplete report |
| Launcher | IoStore, `HarborGame-Windows.pak`, `HarborGame-Windows.ucas`, `HarborGame-Windows.utoc`, `global.ucas`, `global.utoc` | Exit 0, 140 IDs, 12 warnings, 1 explained extra | Exit 1, 6 blocks, 1 warning, no export or publish | Exit 0, 133 IDs, 0 findings | Exit 1, incomplete report |
| Pinned source | Pak, `HarborGame-Windows.pak` | Exit 0, 140 IDs, 12 warnings, 1 explained extra | Exit 1, 6 blocks, 1 warning, no export or publish | Exit 0, 133 IDs, 0 findings | Exit 1, incomplete report |
| Pinned source | IoStore, `HarborGame-Windows.pak`, `HarborGame-Windows.ucas`, `HarborGame-Windows.utoc`, `global.ucas`, `global.utoc` | Exit 0, 140 IDs, 12 warnings, 1 explained extra | Exit 1, 6 blocks, 1 warning, no export or publish | Exit 0, 133 IDs, 0 findings | Exit 1, incomplete report |

The clean Shipping receipt and staged executable fingerprints were measured independently.

| Engine and container | Game target receipt BuildId | Staged Shipping executable SHA-256 |
| --- | --- | --- |
| Launcher Pak | `61469031` | `6ebc46c723c9cc59fc0710097b0fc8f42d251106a10b7c8dbec2342417388e26` |
| Launcher IoStore | `61469031` | `6ebc46c723c9cc59fc0710097b0fc8f42d251106a10b7c8dbec2342417388e26` |
| Pinned source Pak | `255b932a-6146-4d4d-8586-6d1fefd4c35e` | `7468f30a62f93789053ddf90c96d5ec965a47253752f428e4579a4b8453f9ac5` |
| Pinned source IoStore | `5ad73b56-c2d3-4f94-afb9-4b776087baa2` | `7468f30a62f93789053ddf90c96d5ec965a47253752f428e4579a4b8453f9ac5` |

Launcher was Epic Launcher UE 5.9.0 final CL and BuildId `61469031`. Source was UE 5.9.0 CL 0 at revision `3eff67728f3af055923319b71972e86b39cc77bd`. Engine identity was checked against the Game target receipt, and the launch executable in the receipt was hash-compared to its staged counterpart. The container check used the staged file extensions and inventory listings. IoStore evidence includes its companion Pak. Each matched graybox pair selected the same map, fixture, target, Win64 platform, Development configuration, strict mode, archive request, and container. The pairs changed only the selected policy and output location. The production clean run used Shipping and a map without graybox references.

The graybox fixture uses five stock BasicShapes packages, the restricted project material `/Game/Materials/Shared`, and `/Game/Maps/Contamination/Unrelated` forced into the cook with `AlwaysCookMaps`. The exception for `/Engine/BasicShapes/Cube` suppressed the restricted-path finding while leaving its editor-content finding. The requested scene was allowed within the restricted map directory. The inventory retained the engine Entry startup map, which the unlisted-map rule exempts. The two findings on the unrelated map explained one extra ID in the strict inventory. Each QA report counted five editor-content findings, six restricted-path findings, and one unlisted map. The release policy used independent block severities for editor content and unlisted maps with a restricted-material warning. The isolated maps-only control omitted the other rules and blocked the unlisted map with a single finding.

The clean fixture selects the player-start-only map, removes the forced additional map, and excludes stock `/Engine/BasicShapes` from cooking. Without that fixture adjustment, default cook settings can stage stock shapes even when the map has no graybox reference. The missing-scene control retained an incomplete, undetermined report and failed before an export.

## Publication and readback

Every completed local-directory readback matched the original ZIP entry names, lengths and SHA-256 digests with the staged inventory and drop manifest. The export record and manifest agreed on the report SHA-256, warning count and explained-extra count.

| Engine and container | ZIP bytes | Entries | ZIP SHA-256 | Content report SHA-256 |
| --- | ---: | ---: | --- | --- |
| Launcher Pak | 575,222,227 | 41 | `30bce1912aec650394af41748fc25a26dce19bc6bdce4736fd2c41a4a4eb51a2` | `c18e63ba4d3c96217825e564fdaa091ab5ac7042cdf2af5f3ef86defa872b01c` |
| Launcher IoStore | 576,884,941 | 45 | `8bedf7209246fbccc3b44e56ad7b45a9d7b13a6eec4c431e742f352047281978` | `e4c406368b3fb623d92cd358e345f124da1fe2093e25792adf1dcda871a145d5` |
| Pinned source Pak | 1,875,535,091 | 41 | `141a9037ecfafc0198cd7f215535683f450d85eac57a1b63e219d22abac57bd8` | `b08d3c68046e4a00fd1302d9623fe30b7c74f595f91fd701c0970ddcf06f1aaa` |
| Pinned source IoStore | 1,877,175,853 | 45 | `6aad7441d811d8753a5ae943dbcdcb49abaf8a23c83f0524e56cd9dfbe4d7fd6` | `2e982ac4b18dcb3b75419c7a977470082e9d77d88b8146af0f4efc6b98bd1da6` |

One Launcher Pak pair also exercised the live encrypted SMB share and the private HTTPS raw PUT receiver. The same verified export reached both, and independent readback verified each ZIP entry against the staged files. The archive measured 575,221,715 bytes in 41 entries with SHA-256 `d1752db66c6d7c91eeecd85e4e1942366f96bed8eabd6c27ce7cff6a7fe05f06`. The SMB manifest and HTTPS receipt both recorded report SHA-256 `c18e63ba4d3c96217825e564fdaa091ab5ac7042cdf2af5f3ef86defa872b01c`, 12 warnings, and one explained extra. The all-block rerun found 12 blocking findings on the same 140 IDs. It preserved the SMB drop and latest pointer byte-for-byte, kept the HTTP ledger and readback unchanged, made no upload request in the receiver's method log, and produced no export. After saving the receipts and audit, the temporary remote stores and localhost certificate trust were removed.

## Additional checks

The native comparison tests exercised an unlisted map already marked as an expected dependency and required strict verification to fail if an unrelated extra lacked an explanation, even when a different extra was explained. Native rule tests exercised catalog membership, ignored severities, Entry, path matching, and the precedence of block over report. The CLI contracts exercised typed policy selection, format validation, policy-free compatibility, and the HTTP report-digest header. These automated controls complement the real packages in the matrix.

The merged solution built in Release. VSTest passed 163 tests. Pytest passed 549 and skipped 59 opt-in cases in the general regression run. Five isolated reruns of the four Windows preparation-failure cases passed, and the previous UTF-8 preparation-report decoding failure did not recur. The first general pytest attempt lacked the pinned formatter dependencies on its search paths. The complete rerun used the repository-pinned formatter environment and `python/check_format.py` passed.

A separate live Launcher Pak fixture proved that an expected streaming dependency still counts as an unlisted map, and a referenced material under `/Game/Temporary/` produces its own restricted finding. The same fixture passed strict verification and published without a content policy or policy report. A missing required scene also failed under the all-block production policy. With the map rule ignored, an unrelated forced map stayed unexplained and strict verification stopped before changing the existing local drop. The stock `/Engine/BasicShapes/BasicShapeMaterial` staged as an expected dependency and generated an editor-content warning in another strict Launcher Pak run.

## Reproduce

Use a prepared Win64 host, the engine versions and source revision above, Windows SDK 10.0.26100.0, and MSVC 14.50.35717 for Unreal. Keep ample free space for isolated projects, source-engine intermediates, cooked stages, and archived copies. The [fixture procedure](unreal-fixture-reproduction.md) describes engine preparation and the generated map layouts. Run the policy harness once per engine root. For each engine it materializes a fresh project for each container, builds the Editor, generates maps, runs the policy pair and controls, then retains listings, digests, and receipts.

```powershell
msbuild DarkHephy.sln /m /p:Configuration=Release /p:Platform=x64
$env:DARKHEPHY_BINARY = (Resolve-Path out/windows-x64/Release/darkhephy.exe).Path
Get-FileHash $env:DARKHEPHY_BINARY -Algorithm SHA256
$env:DARKHEPHY_QUALIFICATION_OUT = '<existing short local scratch directory>'
$env:DARKHEPHY_QUALIFY_UE59_CONTENT_DETECTION = '<exact engine root>'
python -m pytest python/tests/test_unreal_native_qualification.py -k ue59_packaged_content_enforcement -s -vv
vstest.console.exe out/windows-x64/Release/*_test.dll /Settings:build/tests.runsettings
python -m pytest python
python -m pytest python/tests/test_cli.py -k runtime_stops_after_preparation_failure
```

For the representative Launcher controls, begin with the fixture's generated `Requested` and `Second` maps. Open `Requested` in the Editor and add `Second` as an always-loaded streaming level. Assign a saved material under `/Game/Temporary/` to a staged mesh. Run a strict Pak package selecting only `Requested` with unlisted-map and restricted-content rules at `report`. Run the same package again with no policy and a directory publish step. For the strict negative, force `Contamination/Unrelated` via `AlwaysCookMaps`, ignore the map rule, and keep the temporary material rule at `report`. For the stock material check, remove the forced map and assign `/Engine/BasicShapes/BasicShapeMaterial` to a staged mesh with the editor-content rule at `report`.

For the live provider pair, extend the harness's graybox definition using the [ART-06 provider setup](artifact-publication-acceptance.md). Bind an archive-copy directory store with `latest = true` and a raw HTTPS PUT store to the strict package. Use the ART-06 private bearer worker and grant the exact definition, workflow, publish ordinal, method, header, and endpoint. Run `darkhephy plan provider --engine PATH --file Provider.dh --json` and `darkhephy doctor provider --engine PATH --file Provider.dh --json` before publishing. Then run the same pipeline with a new output location and select a policy that blocks all three rules.

```powershell
darkhephy run provider --engine PATH --file Provider.dh --out provider-qa
darkhephy run provider --engine PATH --file Provider.dh --out provider-blocked --input selected=@production
```

Read back the SMB archive and retrieve the HTTPS record and download over trusted TLS. Compare their bytes and SHA-256 with the verified export. Compare every ZIP entry with the staged files and compare the receipts' policy digest and counts with the original report. Snapshot the committed drop, latest pointer, and HTTP receipt ledger before the blocked run. Count upload methods at the receiver across the blocked run and check that the snapshots still match.

## Release check and verdict

This qualification records evidence for `0.5.12`. The `Release version` job in `.github/workflows/health.yml` applies the version and changelog requirements to pull requests to `main`, including documentation-only changes. Local runs of `python python/release_version.py origin/main HEAD` and `python python/changelog.py check --base origin/main` each returned 1. The version script requires a version above `0.5.12`, and the changelog script requires a new section. The main push release workflow calls the same health workflow before publication. Keeping the qualification at `0.5.12` conflicts with the existing release gate.

Phase C content qualification passed on the four pinned Win64 cells, including the local-directory, SMB and HTTPS publication checks above. Initial Launcher controls encountered an UnrealBuildTool mutex while the independent provider probe was building. The affected controls ran again serially and only their verified outcomes are counted. The draft review documents the release-gate conflict before merge.
