# ART-06 publication qualification

The [Milestone 6 Phase C qualification](content-qualification-acceptance.md) applies this provider setup to content policy reports and blocked publication.

The live gate uses the Windows x64 Release CLI, an actual Epic Launcher UE 5.9.0 installation (CL 61469031), and the native HarborGame reproduction project with its generated `/Game/Maps/Requested` map. All three workflows package Win64 Shipping with strict selected-scene verification and a legacy Pak. Use independent inspection of the destination files alongside the producer's export evidence.

## Live run on December 16, 2026

The 0.5.8 Release candidate built and packaged real HarborGame Win64 Shipping on Epic Launcher UE 5.9.0. Strict verification admitted the selected map and produced a 23-entry archive. The independently hashed source stage matched the package inventory.

| Gate | Result |
| --- | --- |
| ART-01 package evidence | Plan and doctor admitted the selected Launcher build and bound all six publications to the strict package. The staged inventory matched the published manifest by relative path, bytes, and SHA-256. |
| ART-02 naming and public inputs | The combined workflow published `HarborGame-Win64-Shipping-42.zip` with explicit integer and boolean overrides. The separate raw PUT used the default `HarborGame-Win64-Shipping.zip`. |
| ART-03 verified export | The measured archive size and SHA-256 matched the original export at both SMB destinations and all three HTTPS destinations in the combined run. Each destination contained the same 23 stored entries, and each entry's size and SHA-256 matched the original stage. The separate raw PUT matched its own original archive and stage. |
| ART-04 SMB publication | The mapped-drive copy and its duplicate returned the same immutable receipt and latest pointer. The UNC move ran last, carried a verified manifest and receipt, omitted latest, and removed the disposable ZIP while preserving the strict stage. |
| ART-05 HTTPS publication | Actual multipart POST used custom part names, the custom channel header and confirmation headers, and typed package context and overrides. Actual JSON PUT decoded the embedded archive and preserved typed metadata. The retry route stored the archive, interrupted the connection before confirmation, and confirmed the same idempotency key on replay. An unauthorized download returned 401. A conflicting replay returned 409, and the confirmed bytes remained readable and unchanged. |

The SMB run used the existing encrypted share and the worker's Windows logon. The HTTPS run used a private loopback listener on the build PC, forwarded over SSH with normal Windows certificate validation. The test secret reader supplied a disposable bearer through the production worker pipe. Cloud secret lookup, a new explicit SMB credential session, other engine distributions, and live ZIP64 transfers are outside this run's coverage.

## Observed controls

| Gate | Result |
| --- | --- |
| ART-01 and ART-02, native contract | Release solution built with MSVC v145. All 148 native tests passed, including publication identity, replay, and typed naming. |
| ART-03, controlled ZIP boundaries | Standard-library readback passed for stored ZIP and ZIP64, including a 4,294,967,295-byte member, the subsequent offset, and 65,535 entries. |
| ART-04, controlled faults over live SMB | The native archive test passed on the existing encrypted share with disposable payloads. It covered metadata and archive readback, conflicting names, tampered committed bytes, lock contention, interruption between immutable commit and latest promotion, retry, and preservation of the prior latest pointer. |
| ART-05, controlled HTTP and secret cases | The existing wire, receipt, and secret fixtures passed as part of the 36 targeted pytest cases, including transient status retries, interrupted uploads, redirects, missing confirmation, and source tampering. |
| ART-05, production grant and confirmation rejection | The changed header grant failed before package execution. Separately, the real HTTPS service stored a strict Harbor ZIP and supplied an incorrect byte count. The Release CLI rejected the confirmation and kept blocked and pending markers without issuing a completed receipt. |

## Cleanup and regression checks

After readback, the operator verified removal of both generated remote scratch roots, the service and tunnel, the temporary Windows trust entry, and the disposable credentials. The original encrypted SMB share and mapped drive were still available. Compact evidence was retained privately.

The repository format check passed. The wider Python regression run passed 535 tests with 49 skips. The separate 36-case publication run enabled the ZIP64 opt-ins.

## Reproduction

1. Build the [Release solution](native-development.md#build-the-cli-and-domain-tests). Use the [Harbor launcher procedure](unreal-fixture-reproduction.md) to materialize the project into `<work>/p`, build HarborGameEditor, and generate the maps. Give both the project and the operator directory fresh, local, writable roots. Keep the operator directory outside the project and definition.
   Run the project preparation commands from the Dark Hephy checkout. Set the paths in the example to absolute paths on the initiating PC.

   ```powershell
   python python/qualification/unreal/unreal_qualification_fixture.py materialize "$HarborScratch/p" --engine $LauncherEngine
   @'
   format 2
   engine unreal { project = "p/HarborGame.uproject" }
   pipeline editor { build { role = editor } }
   '@ | Set-Content -Encoding ascii "$HarborScratch/Build.dh"
   & $ReleaseCli run editor --file "$HarborScratch/Build.dh" --engine $LauncherEngine --out "$HarborScratch/editor"
   python python/qualification/unreal/unreal_qualification_fixture.py maps "$HarborScratch/p/HarborGame.uproject" $LauncherEngine "$HarborScratch/maps"
   ```

2. Allocate an isolated SMB scratch root accessible by both its mapped-drive and UNC spelling. The script creates provider stores beneath that root. Before the test, check capacity for the server's decoded copies, wire staging, share drops, Unreal cache, stage, and local verification download. The configured server budget includes a conservative allowance for the incoming request and its decoded archive.
3. Run the qualification server on a private worker. Supply a short-lived, hostname-matching TLS certificate trusted by the initiating Windows user and a locally generated random test bearer token. Save the same token as `token.txt` and the public certificate as `cert.pem` in the protected local operator directory. Keep the private key on the service side. The receiver uses only Python's standard library and listens on loopback. The fixture understands the route layout in the checked-in example, including the client's JSON layout with the file property last. It is a single-process qualification tool.

   ```powershell
   python python/qualification/artifacts/artifact_qualification_service.py --root STORE --certificate CERT_PEM --key KEY_PEM --token-file TOKEN_FILE --budget 10737418240
   ssh -o BatchMode=yes -o StrictHostKeyChecking=yes -o ExitOnForwardFailure=yes -N -L 127.0.0.1:18443:127.0.0.1:18443 WORKER
   curl.exe --fail --noproxy '*' https://localhost:18443/health
   ```

4. Run the harness from the repository root, with absolute paths to the binary, engine, Harbor scratch, operator scratch, and a trusted Python interpreter. Use forward slashes in SMB paths. Both must designate the same new scratch root.

   ```powershell
   $job = @(
       '--binary', $ReleaseCli,
       '--engine', $LauncherEngine,
       '--work', $HarborScratch,
       '--operator', $OperatorScratch,
       '--secret-python', $TrustedPython,
       '--mapped', 'Q:/qualification',
       '--unc', '//fileserver/qa/qualification'
   )
   python python/qualification/artifacts/artifact_qualification.py @job
   python python/qualification/artifacts/artifact_qualification.py @job --existing-profile --workflow default_name
   python python/qualification/artifacts/artifact_qualification.py @job --existing-profile --workflow bad_confirmation
   ```

The [format 2 example](../examples/artifact-qualification/Build.dh) takes a build number and a candidate flag. The harness overrides them with `42` and `true`, then grants the exact HTTPS method, endpoint, authorization alias, custom header and publish ordinal. The fixture reader supplies the disposable token through the production worker's bearer encoder and private pipe. Azure and AWS SDK calls are outside this qualification. For a studio deployment, see [publication grants](providers.md#http-operator-grant-and-receipts) and [secret stores](secret-stores.md).

The main workflow copies to the mapped drive twice, sends the same archive as multipart POST, JSON PUT, and raw PUT, then moves that archive through the UNC alias. The multipart response uses custom confirmation headers. The retry route commits once, disconnects before confirming, and confirms only on replay. The harness compares both SMB archive manifests, receipts, entry names, file sizes and extracted SHA-256 digests. It independently downloads each HTTP archive and compares it to the original export and the SMB inventory. It also checks that the conflicting HTTP replay leaves the good download readable and unchanged. The default-name route uses its own strict package. The bad-confirmation route stores its own package and returns an incorrect size.

For controlled boundaries, set `DARKHEPHY_BINARY` to the same Release CLI and `DARKHEPHY_QUALIFY_VSTEST` to the x64 native test runner. Set `DARKHEPHY_QUALIFY_ZIP64=1` for the large-size and entry-count gates. Allow at least 8 GiB on local scratch for those tests.

```powershell
python -m pytest python/tests/artifacts/test_verified_zip.py python/tests/artifacts/test_http_publication.py python/tests/provisioning/test_secret_worker.py
```

5. Retain private logs, receipt summaries and readback results in protected storage. Stop the service and tunnel, remove the approved test-owned paths and temporary token and certificate material, and verify that the exact roots, listener, and temporary trust entry are absent.

## ADP-02 requalification for DIST-02

Use the candidate Windows x64 Release binary and the strict Harbor package in the reproduction above. Retain the
candidate SHA, expected and actual outcomes, and independent manifest, receipt, and byte readback.

- On the encrypted SMB share, run mapped-drive directory and ZIP copy, verified replay, and UNC ZIP move. Verify
  alias resolution, preserved stage bytes, source ZIP removal after success, optional latest promotion, and immutable
  conflicts. Rerun contention and interruption with `directory_test.dll` and the mounted worker with
  `DARKHEPHY_QA_TEST_SHARE`. For deployments using explicit logon, run `QualifiesExplicitSmbCredential`
  with its disposable credential fixture.
- On the operator-scoped HTTPS route, use hostname-valid TLS and the existing secret worker grant. Run multipart
  POST with custom parts, headers and confirmation, JSON PUT, and raw PUT. Verify changed-grant rejection,
  unauthorized retrieval, independent digest and size readback, same-key retry after disconnect, conflict preservation,
  and bad confirmation with pending and blocked markers and no completed receipt.
- Recheck scoped UGS Editor ZIP reuse and receipt readback through the shared verified ZIP boundary. Run the existing
  Perforce submission and sync qualification and compare the bundle and changelist identities.
  [UGS acceptance](ugs-perforce-publication.md)

The local directory worker and HTTP loopback suites use disposable data and fixtures. The DIST-02 cases require
operator transport and authorization evidence.
