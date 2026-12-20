# Infrastructure providers and extension SDK

Providers translate typed operations into the systems a studio already runs. [Artifact stores](#artifact-stores) describes the directory and HTTP providers available in the CLI. The remaining sections describe the v1 provider design. v1 ships a usable local path for every common workflow. A project needs only an engine declaration for local validation, testing and packaging. Providers are resolved from the pinned installation or agent profile when an operation actually needs them.

The CLI also supports [named secret stores and selected consumers](secret-stores.md) backed by Azure Key Vault and AWS Secrets Manager.

## Source control

| Provider | v1 read path | Write and maintenance path |
| --- | --- | --- |
| Git | Inspect the existing worktree, resolve HEAD and local modifications, identify submodule revisions, materialize an exact revision to a disposable worktree. Clone/fetch only when explicit provisioning owns checkout. | Branch, commit, tag and push belong to protected release/source operations in a later provider revision. Never pull into an active developer worktree. |
| Git LFS | Detect tracked patterns and verify required inputs are hydrated. An unresolved pointer names the path and fails preflight. A provisioned checkout may fetch LFS for the exact revision before execution. | Health checks and object verification precede publication. LFS upload follows the explicit protected write path. |
| Perforce | [Inspect the selected stream client and verify a submitted project or engine snapshot](perforce-source.md). Separate planned capabilities cover materialization and shelves. | Later source-write provider opens/reconciles the approved file list, creates a changelist, shelves for review and optionally submits with protected credentials. |

When both Git and Perforce are detectable, require an explicit host source binding. A plain directory can run local read-only workflows with a scoped input inventory and `source.provider = directory`. Immutable-release or shelf workflows require a source provider with the corresponding capability. The CI checkout is authoritative. With an already populated worktree the default action is inspect. An unexpected base revision or stale shelf fails before engine execution.

## Stores, acceleration and services

| Family | v1 contract and reference implementation | Subsequent integrations |
| --- | --- | --- |
| Artifact store | [Typed verified publication](#artifact-stores). The directory provider supports local disks and mounted shares that pass the commit and locking probes. The [HTTP provider](#http-artifact-publication) sends verified ZIPs to approved studio APIs. | S3, Azure Blob, GitLab Packages, GitHub Releases |
| Symbols | Enumerate symbols from build receipts and verify build IDs against the binary. v1 inventories and retains local symbol bundles separately from player packages. | SymStore/studio servers, verified upload, retention and authorized cleanup |
| Engine cache | Adapter can bind an existing UE DDC/Zen configuration and report cache identity and availability. Cache contents remain disposable. v1 uses the provisioned engine defaults. | Explicit generate, verify, upload and download for Zen, Unreal Cloud DDC or studio providers |
| Distributed builder | Local execution is the v1 default. Record compiler, acceleration provider identity and target limits. The builder receives a bounded build request. | FASTBuild, SN-DBS and Incredibuild after independent compatibility tests |
| CI reporter | Consume structured redacted events, JUnit and product manifests. v1 ships file/console outputs and reference jobs for five hosts. | Rich host-specific folding, nested blocks, warning annotations, build statistics and release reporting |

### Artifact stores

The [ART-06 Harbor qualification](artifact-publication-acceptance.md) exercises the directory and HTTP paths together with a strict Unreal package and independent destination readback.

The artifact contract describes game packages with Game, Client or Server roles, Editor bundles and tool bundles. Each manifest records relative file paths, byte counts and SHA-256 digests. Receipts for Perforce source can carry the project provider and revision, project and project code changelists, Unreal Build.version changelist, Epic revision, and Perforce engine import changelist and attestation digest.

The content identity hashes the compact UTF-8 content manifest with SHA-256. The manifest includes a format version, product descriptor, game role where applicable and file evidence ordered by relative path. Identical content keeps the same identity across destinations, logical names and changes to origin metadata. A provider receipt carries this content identity and the location assigned by the provider. The Windows directory provider accepts publication with or without a logical name. Tree publications retain their original receipt bytes, keys and replay paths. Archive publications have their own receipts and use the resolved build and verified files to identify a drop within a store.

[UGS editor bundles](ugs-editor-bundles.md) use the same verified ZIP64 exporter with a stream-root layout, an independent editor code changelist and a stable archive filename.

### Verified ZIP exports

A format 2 strict package can request a local `archive = zip` export on Windows. The exporter reads the qualified staged files and preserves their exact relative paths with forward slashes and UTF-8 names. Entries use ZIP's stored method with fixed metadata and stable path order. ZIP64 records are used when a size, offset or count reaches its ZIP32 sentinel. The resulting `exports/<stem>.zip` sits beside the step's Unreal output directories.

The exporter checks the staged inventory while streaming each file. It then reopens the private ZIP and checks its records, entry set, CRC-32, sizes and SHA-256 digests against the verified inventory. A rename commits the completed file without replacing an existing ZIP. The result records the archive's bytes and digest separately from the package content identity. A cancelled or failed export removes its temporary file. Force-terminating the process can leave a dot-prefixed `.tmp` beside that run's export directory. It has no final ZIP name and later exports use a fresh temporary file. A publish step that omits `archive = zip` consumes the verified file tree and uses the existing replay contract, even when the package also exports a ZIP.

Set `DARKHEPHY_QUALIFY_VSTEST` and `DARKHEPHY_BINARY`, then run `python -m pytest python/tests/artifacts/test_verified_zip.py` to check interoperability with Python's standard ZIP reader. Also set `DARKHEPHY_QUALIFY_ZIP64=1` to check a real 4,294,967,295-byte member, a subsequent offset past the ZIP32 limit and a ZIP with 65,535 entries. The size case needs about 8 GiB of free scratch space while running and retains its generated ZIP in the pytest scratch directory.

### HTTP artifact publication

Format 2 pipelines on Windows can publish a verified ZIP or ZIP64 export to a studio HTTPS API. The nearest preceding package must be strict and both steps must select `archive = zip`. The [studio API example](../examples/http-publication/Build.dh) sends typed build metadata and the archive together. Adapt it to a qualified project and an approved endpoint.

The store requires `provider = http`, a literal `endpoint` and a bare `method = post` or `method = put`. The endpoint uses an exact lowercase HTTPS authority, optional numeric port and literal path. User information, query strings, fragments, percent encoding and interpolated URLs are excluded. The Windows client verifies certificates using the worker's existing trust configuration and connects directly. Redirects, automatic authentication and cookies are disabled.

| Store fields | HTTP request body |
| --- | --- |
| Omit `file_field` and `body` | `application/zip` with the archive bytes. The `Content-Disposition` header carries the resolved ZIP filename. |
| Set `file_field`, optionally set `body` and `metadata_field` | `multipart/form-data` with an `application/json` part and an `application/zip` part. The metadata part defaults to `metadata` and the file part carries the resolved ZIP filename. |
| Set `encoding = json` and `file_field`, optionally set `body` | `application/json`. The named file property carries the streamed standard padded base64 ZIP. Other top-level properties come from `body`. The `Content-Disposition` header carries the resolved ZIP filename. |

A body is an object of scalar properties with identifier keys. Values can be string, boolean and integer literals, or direct references to typed public parameters, constants and imports. Public enum values are JSON strings. Use `$project`, `$engine`, `$engine_version`, `$target`, `$role`, `$platform` and `$configuration` to read the bound package's verified origin. Project, role, platform and configuration use the same labels as package naming. Engine version in the HTTP body carries the qualified engine build label. A global declaration with the same name as a build-context variable is a binding error. JSON quoting preserves UTF-8 strings and escapes JSON syntax. File and metadata field names accept ASCII letters, digits, underscore and hyphen. The HTTP client streams every wire shape with Content-Length. It checks cancellation between I/O calls, uses 15-second I/O timeouts and caps an upload attempt at 30 minutes with at most one outstanding I/O call.

Configure the expected response headers with `digest_header` and `size_header`. The defaults are `X-Artifact-Sha256` and `X-Artifact-Size`. After storing the ZIP, the API must return a successful 2xx completion status with exactly one value for each header. Send the lowercase SHA-256 and decimal ZIP byte count calculated from the stored bytes after multipart parsing or base64 decoding. A 202 or 206 response is incomplete. A conflict, redirect or invalid confirmation fails publication and requires operator reconciliation. The client discards the response body. The ZIP is checked locally before upload and hashed while streaming.

#### HTTP operator grant and receipts

Use a profile outside the checkout. For example, a grant matching the studio definition uses the following store entry.

```json
{
  "endpoint": "https://builds.studio.example/api/artifacts",
  "method": "post",
  "authorization": "upload_token",
  "headers": {"x-artifact-channel": "qa"},
  "receiptRoot": "D:/Worker/Receipts/Harbor",
  "idempotency": true
}
```

Put the grant in `stores.studio_api` and grant `read`, `write_scratch` and `publish` for a run. The grant and the definition must agree on the exact endpoint, method, authorization alias and custom headers including their values. Custom request headers use lowercase `x-` names and public ASCII values. The client owns authorization and framing headers. For version-pinned bearer authentication, add `read_secret` and an exact workflow and step grant with `consumer = "http"`. Omit both authorization fields for anonymous uploads. Check and plan validate grants without contacting the service or reading a token. [Secret store and profile details](secret-stores.md)

Create `receiptRoot` on a fixed local volume outside the checkout and restrict it to the operator and worker. Share the same ledger across invocations that can send the same request. The receipt filename is the stable request key. The JSON evidence records the endpoint hash, method, content identity, archive name, byte count and SHA-256. The receipt excludes request headers, metadata values, credentials, URLs and server-authored text. A matching completed receipt returns the original result without another upload. The receipt represents the confirmed upload at the time of publication.

Set `idempotency` only when the endpoint atomically deduplicates the `Idempotency-Key` and returns confirmation for the original successful request on replay. The key binds the destination, method, verified build and archive, filename, body shape and public request values. With a grant, the client retries transient transport failures and HTTP 408, 429, 500, 502, 503 and 504 up to three attempts per run. Keep the endpoint's deduplication record for the full period in which requests may be replayed. A request without that grant is sent once. An interrupted run leaves a durable pending marker before the first possible send. If there is no receipt and replay is unavailable, reconcile with the API and retain the marker until an operator confirms whether the service stored the ZIP. Keep the same request settings and ledger while reconciling.

### Shared-folder archive publication

A format 2 pipeline opts in at both the package and publish steps. This example uses a relative local store. For a mounted share, the same definition can use a path such as `Q:/Harbor/QA` or `//server/qa/Harbor` with the corresponding operator grant. Use plain forward-slash paths with the mounted drive visible in the worker's logon or an authorized UNC share. The profile's `allowedRoot` must be an existing directory and use the same drive or UNC spelling as the store. The tree publication eligibility and profile requirements apply to archive drops.

~~~dh
store qa { provider = directory path = "artifacts/archives" transfer = copy latest = true }

pipeline qa_drop {
    package { scenes = [@harbor] strict = true name = "Harbor-Win64-QA" archive = zip }
    publish { to = @qa archive = zip }
}
~~~

Read the archive at `builds/<artifact-key>/<logical-name>.zip` beside `manifest.json` and `receipt.json`. The manifest records the resolved strict build and file inventory. The key hashes the compact manifest without its final newline. The receipt records the content identity, manifest digest, archive byte count and SHA-256. Use `latest.json` to find a committed receipt when `latest = true`. The pointer contains a store-relative receipt path. Its update replaces a file by same-filesystem rename under the store lock. Give readers read access and restrict write access to authorized publishers. Readers should enumerate `builds/` or read the pointer.

The store keeps an immutable build keyed by store name, resolved build and verified file evidence. The logical name does not change the key or content identity. Replay checks the receipt, manifest and archive bytes before returning the original location. Reusing the same key with another logical name or differing archive evidence is a conflict. A new build key can reuse a logical name.

The provider serializes publishers with an exclusive byte-range lock. It checks lock exclusion, the destination's directory rename and collision behavior, and the file replacement operation when needed. It stages and flushes the archive and metadata privately on the destination, reads them back and commits the complete directory in one rename. An interrupted publisher can leave provider-owned private staging. The next lock holder reclaims it. If publication stops after the immutable build commits, retry with the same evidence. When enabled on the original commit, replay can finish the latest update while its recorded predecessor is still current. Replaying an older build cannot displace a newer pointer. A build first committed with `latest = false` remains available by its immutable path.

Copy is the default. Move verifies and commits the same destination bytes, completes any latest update, then deletes only the original file identity of the disposable ZIP export. The source stage and build evidence remain available. If the OS denies ZIP cleanup after commit, the CLI reports that cleanup is pending and returns the committed receipt. A retry can reconcile a committed move with its ZIP already gone. A later publish step can regenerate an export from the verified stage.

#### Explicit UNC authentication

Omit the `credential` field when the worker already has access through a drive mapping or its Windows session. To sign in with separate outbound credentials, declare a secret input and reference it on the UNC archive store.

~~~dh
secret_store worker_secrets { provider = azure_key_vault }
secret qa_login { store = @worker_secrets }

store qa {
    provider = directory
    path = "//fileserver/qa/Harbor"
    credential = @qa_login
    latest = true
}
~~~

The operator profile must grant `read_secret` and `publish`, in addition to the normal run effects. Its `stores.qa` entry specifies the UNC `allowedRoot` and `"credential": "qa_login"`. Give the matching `secretAccess` grant the exact definition, workflow and publish step ordinal, with `"consumer": "smb"`. Use the existing Azure Key Vault or AWS Secrets Manager fields to pin a secret version. The text value is a JSON object with `username` and `password`. The account can be a Windows `DOMAIN\user` or a user principal name. Keep the operator profile, worker script and Python interpreter outside the project checkout.

Planning checks the permitted path and identifies the secret alias without resolving the remote share or fetching the secret. At publication the trusted secret worker sends the credential through a private process pipe. Dark Hephy opens an isolated Windows network logon for the UNC operation and releases it when publication ends. This mode requires a locally staged project and run output. It creates no drive mapping and accepts no credentials in paths, public parameters or command arguments. [Secret store and profile details](secret-stores.md)

### Directory QA drops

The CLI publishes strict selected-scene Win64 Game packages with legacy Pak on a qualified Unreal Launcher installation. Development, Shipping and DebugGame can publish. Development and DebugGame can also require boot verification. Each publish binds to its nearest preceding package step, whose strict setting must resolve to true. After a successful strict comparison and any requested boot check, the producer supplies the selected scene IDs, optional boot evidence and staged file inventory. Publication checks the product and resolved build against the plan before calling the directory provider. Client and Server packages, Editor bundles and tool bundles require their own qualified producers before they can publish.

With no profile, a relative directory store resolves beneath the directory that contains `Build.dh`. To switch destinations, keep the pipeline and store name and change the store's `path`. For a mounted QA destination, the operator provides an existing allowed directory, grants `publish` to the job and binds the store name to that root in `DARKHEPHY_PROFILE`. Use forward slashes in the definition, for example `Q:/Harbor/QA` with the mapped drive available to the worker's service account. The supported profile fields for publication are `schema`, `effects` and `stores.<name>.allowedRoot`. The broader engine and source settings shown below describe the host profile design.

New Unreal receipts use manifest schema 2 and type `unreal-selected-scene-pak`. The identity records the engine provider, qualified engine build, role, configuration, platform, architecture and target when resolved. Equivalent implicit and explicit defaults produce the same key when their resolved identity and file evidence agree. Identical files from different resolved variants produce different keys.

Development publication can replay an existing schema 1 `unreal-win64-development-legacy-pak` drop under its original key. The provider requires an exact historical manifest and rechecks both the committed payload and current stage. The historical receipt records the package type and file evidence without an engine build or target. A conflicting receipt or payload fails publication. New Development drops use schema 2.

The store creates one directory per SHA-256 key. The key is the SHA-256 of the compact UTF-8 manifest, with keys in receipt order and files sorted by relative path. Each completed directory contains `receipt.json` and the package tree under `files/`. Enumerate immediate key directories with a valid receipt. The dot-prefixed entries are reserved for the provider. Give publishers exclusive write access to the store and its directory paths and readers read access to completed drops. Use a filesystem that honors Windows exclusive byte-range locks, flushes and same-filesystem directory rename without replacement. The provider probes exclusion through a separate handle and tests rename and collision behavior before copying a new drop.

The provider keeps staged bytes on the destination filesystem and flushes the files and receipt before the final write-through directory rename. A retry with the same verified manifest checks any committed receipt and payload before returning it. The next lock owner reclaims abandoned provider staging after the previous owner's lock is released. A conflict fails with the existing drop left in place. A later cook can produce different bytes and therefore a different key. The supported replay unit is the verified manifest within the provider.

### Qualification

Use Python 3.12 with the project's latest stable pytest dependency and build the Release CLI. Set `DARKHEPHY_BINARY` to the executable, `DARKHEPHY_QUALIFY_UE58` to the qualified Launcher install and `DARKHEPHY_QUALIFICATION_OUT` to an existing local scratch directory. Run `python -m pytest -s python/tests/unreal_qualification_checks/test_unreal_scene_cli.py -k local`. The local test creates a fresh fixture and checks the receipt key, paths, sizes and staged digests, the repeat publish, and rejection of the package containing an unexpected map. The 0.1.10 local qualification published the 41-file Win64 fixture, verified the committed payload against the package inventory, returned the same receipt on replay, and left the store unchanged after strict verification rejected the unexpected map.

On December 9, 2026, the 0.1.13 local controls passed on Windows 11 build 26300 with NTFS, Python 3.12.14, pytest 9.2.0 and VSTest 18.11. The UE 5.8.4 Launcher CLI (CL 58902052, BuildId 55116800) published 41 verified files, returned the same receipt on replay, and rejected the injected map with the drop unchanged. The separate provider control observed a 1 MiB orphan after the test host exited, reclaimed it, and verified one completed drop with matching receipt and payload digests. Three distinct publisher processes ran on that Windows client.

For mounted qualification, set the following variables in the worker's Windows session.

- Set `DARKHEPHY_QA_TEST_SHARE` to an existing mapped drive or UNC test directory explicitly authorized for writes by the share owner. Each mounted case gets its own fresh `darkhephy-qa-*` child and retains it for review.
- Set `DARKHEPHY_QUALIFY_VSTEST` to the full path to the Visual Studio native MSTest console. The Release `artifacts_test.dll` must be beside the CLI.

Run `python -m pytest -rs -s python/tests/unreal_qualification_checks/test_unreal_scene_cli.py python/tests/artifact_qualification_checks/test_directory_worker_qualification.py -k mounted`. Require two passing cases. The 5.8.4 case runs the qualified CLI, verifies the manifest key and payload SHA-256 digests, checks replay and rejects the contaminated cook without modifying the drop. The provider case uses a small fixture and separate native MSTest test hosts. It exits a publisher at a mid-copy checkpoint without unwinding, observes only private staging, and then confirms orphan recovery. A second process contends while the retry has a complete private receipt and still holds the lock. Releasing the retry makes one receipt and payload visible, and both successful processes return the same key. The provider's lock exclusion and collision-safe rename probes also run on that destination.

Retain the CLI package inventory, QA result, worker logs and provider result outside Git. Record the Windows client and share protocol, server or appliance version if known, and whether the run used a mapping or UNC. The worker processes run on one client. Cross-client exclusion and visibility, server restart and storage-loss behavior require separate observations.

For the bounded archive provider qualification, set `DARKHEPHY_QA_TEST_SHARE` to a fresh approved scratch directory on the mounted share and `DARKHEPHY_TEST_ARCHIVE_SHARE_ALIAS` to its UNC spelling. Run the native `PublishesArchiveToDirectory` test. It creates three small scratch stores for copy and move, interrupted promotion and replay, corruption refusal, and competing publishers. Remove only the generated scratch with the operator's approval. With those variables unset the same test runs on local storage. `python/tests/artifacts/test_verified_zip.py` also checks the published ZIP and receipt with Python's reader and recovers a partial transfer after a separate local test host exits.

### Mounted observation

On December 9, 2026, both 0.1.13 mounted cases passed through a Windows SMB drive mapping to a server off the client. The client ran Windows 11 build 26300, Python 3.12.14, pytest 9.2.0 and VSTest 18.11. The server version and negotiated SMB dialect were unavailable to the test account. Each case used its own fresh child under the authorized test root.

| Case | Observation | Receipt SHA-256 |
| --- | --- | --- |
| UE 5.8.4 Launcher Win64 CLI, CL 58902052 and BuildId 55116800 | Verified 136 package IDs and 41 payload files (514903550 bytes). Replay returned the same receipt. The injected unrelated map was rejected and the share contents for the drop matched their prior digests. | 03e634d4650c0a6d7a1202bc50b943d2bf77b457fdadb2d34db933c93e36ce1e |
| Native directory provider | An interrupted publisher left 1 MiB in private staging and no completed drop. The retry reclaimed the orphan. Two competing processes returned the same key after one verified rename. | 31ef3eda2480bb4f95c7029ea03394f8e4c51b0cafca6a3004494dba5b1f6390 |

The interruption, retry and contender ran in three distinct processes on one Windows client. The result covers this SMB destination and client session. Cross-client behavior, server restart and storage loss remain untested.

## Extension contract

Built-ins use private C++ interfaces. A third-party extension is an installed executable plus a declarative manifest. The process boundary avoids shipping a compiler-specific C++ ABI and permits a studio to use another implementation language. The SDK delivers a C++ helper, descriptor schema, protocol fixtures and a directory-store sample. The editor reads descriptors without starting provider executables.

```json
{
  "id": "studioarchive",
  "version": "1.2.0",
  "protocolMajor": 1,
  "kind": "store",
  "executable": "bin/studioarchive",
  "capabilities": ["artifact.put_verified"],
  "fields": {
    "bucket": { "type": "string", "required": true },
    "credential": { "type": "binding", "required": true }
  }
}
```

Use one UTF-8 JSON object per line over stdin/stdout, with stderr reserved for diagnostic logs. The host sends `hello` (protocol major/minor, run ID), then numbered requests with `id`, `method` and `params`. The provider echoes `id` with either `result` or `error { code, message, retryable }`. Optional events omit `id` and carry a step ID. A major mismatch fails negotiation. Unknown optional response fields are ignored within a major. Enforce per-message size, time and child lifetime bounds. Stage large binary products in the assigned directory and pass manifest references. On cancellation send `cancel` with the active request ID, then apply process-tree cleanup. A missing response after a side effect is an indeterminate result and requires receipt reconciliation.

The installed catalog associates unique namespaced task IDs with schemas, required input/output types and effects (`read`, `write_scratch`, `publish`, `source_write`). The engine namespace belongs to its adapter. Reject collisions with built-ins or another registered provider at bootstrap. Plan and check reject a publish without an earlier product, or an extension whose declared effects exceed the agent policy.

## Installation and trust

The release bundle includes CLI, engine adapter, language catalog and signature-verified manifests with exact versions and file digests. `bootstrap` selects the bundle version matching the invoking CLI. Install via temporary directory, validate before atomic activation, retain the previous good version on failure. Projects run offline against installed bundles; no plugins are downloaded during `run`. Record all resolved digests in provenance. Separate caches by user and bundle identity. Engine installs, SDKs, game dependencies and project virtual environments stay under their existing owners.

The host profile is operator-owned, outside the game checkout. Its schema maps engine associations to absolute tool roots, provider IDs to pinned manifest digests, credential names to OS/CI secret references, and permitted store/work roots and effects to job classes. A release worker grants `publish` only to its configured store namespaces. Untrusted change jobs have read/scratch effects, isolated accounts and no release credentials. Resolve a credential just before its provider call and expose it only to that child using the provider's secret channel. A process boundary enables failure containment; OS accounts, container/VM isolation and job credentials enforce privilege. Protect engine plugins and game code as executable inputs on change workers.

Provider settings never override pipeline semantics invisibly. A profile may locate a tool or deny an effect. A profile-selected test harness, target mapping or cache impacting the result must appear in the plan/provenance. Missing permissions, credentials or capabilities identify the binding and operation without exposing secret material.

### Environment preparation grants

The schema 1 operator profile accepts a `prepare` object with `tool` and `sdk` keys. Each grant covers one dependency name and exact numeric version. Set `DARKHEPHY_PROFILE` to the operator-owned file and `DARKHEPHY_DEPENDENCY_ROOT` to an existing operator-controlled directory. Keep profile, payloads and dependency root out of game-controlled paths. Give the provisioning worker exclusive write access to the dependency directories and protect ancestor paths against modification by game jobs.

~~~json
{
  "schema": 1,
  "prepare": {
    "tool": {
      "compiler": { "version": "3.2", "sourceRoot": "D:/WorkerStaging" },
      "formatter": {
        "version": "1",
        "provider": "installer",
        "payload": "D:/WorkerPayloads/formatter.exe",
        "sha256": "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
      }
    },
    "sdk": {
      "console": {
        "version": "7",
        "provider": "archive",
        "payload": "D:/WorkerPayloads/console.tar",
        "sha256": "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
      }
    }
  }
}
~~~

Replace the example digests with the lowercase SHA-256 of each independently verified payload. Use absolute paths with forward slashes. Grants remain independent of publish effects. Omitting a grant denies preparation, and profiles without `prepare` continue to support publication.

| Provider | Accepted payload and approval |
| --- | --- |
| Staged directory | A grant with just `version` and `sourceRoot` reads the matching entry in the [worker dependency layout](workflows.md#inspect-workflow-dependencies), for example `D:/WorkerStaging/tool/id-compiler`. Windows previews fingerprint its files and directories. This grant authorizes copy and verification only. |
| Managed archive | An explicit `archive` grant approves one pinned local uncompressed POSIX USTAR file. Put the dependency's files directly at the archive root with paths such as `version.txt`, `bin/tool.exe` or `include/sdk.h`. The reader supports regular files and directories, UTF-8 names, and ordinary USTAR headers. It rejects escaping names, duplicates, Windows name aliases, links, special entries and extensions such as PAX and GNU long-name headers. The limits are 8 GiB and 100,000 entries. |
| Unattended installer | An explicit `installer` grant approves one pinned standalone Windows x64 PE executable from a trusted supplier. The executable must run as the non-elevated worker, accept the fixed arguments `--destination <private-directory>`, write the complete worker-layout payload to that directory and exit 0. It receives a private temporary directory, runs detached with a write-restricted token and has a ten-minute limit. It must work as a single process. The job prevents child processes and terminates the installer on cancellation or worker exit. Exit codes requesting reboot are failures. |

Provisioning writes on Windows x64 with a local fixed NTFS dependency root. Keep roots short enough for standard Win32 paths. Linux and macOS can preview existing staged grants and inspect installed custom dependencies. Managed archive and installer grants require Windows x64. The archive provider does not download or invoke extraction software. The installer provider has no shell, MSI handler, arbitrary arguments, interactive setup or privilege elevation. Its token and job restrict execution for trusted installers. Use a dedicated worker account and treat the pinned executable as trusted code. The provider does not provide network or VM isolation.

The Windows library takes a typed proposed action and the current operator grants. It rechecks the requested kind, identity, version, source and destination before materialization. The installer and archive use verified private copies of the payload. Work goes to a reserved directory beside the destination, and the library takes an exclusive per-destination lock. The existing worker inspection contract verifies the private result before publication. A single directory rename commits the verified tree and receipt without replacement. Named NTFS data streams, reparse points and hard links in the tree are rejected.

If a proposed action races with another worker, the provider checks the current grant and source again. It reuses a published result when the receipt matches the grant and installed file inventory. It preserves existing directories with missing or mismatched receipts. A newly planned run can reuse a satisfied installation without proposing a provider action. After failure or interruption, retry with the same grant or a newly verified payload. The next lock holder reclaims owned private staging and proceeds from a clean directory. Keep provider-reserved entries beginning with `.darkhephy-prepare-` under worker control. If a diagnostic names an unrecognized reserved directory, inspect it before moving it out of the worker root.

Use an externally prepared dependency root with workflows that omit setup. Preparation grants apply to missing custom tools and SDKs, while the worker operator installs and maintains Unreal, its bundled tools, MSVC and the Windows SDK. A recipe declaration cannot select an installer, source root, digest or operator profile. The CLI uses these providers only during explicit workflow setup. It reloads the operator profile for each planned action. Removing or changing a grant can stop a run even when the initial preview was preparable. [Run with a selected environment](workflows.md#run-with-a-selected-environment)

### Planned v1 operator profile

The service account sets `DARKHEPHY_PROFILE` to an absolute path it controls. Without an explicit profile, use the installed built-ins, the current worktree, the engine's project association, scratch storage and local directory stores under the project. On an untrusted CI worker the provisioner must supply a restricted profile. The job's launcher owns the environment and profile file permissions. A field in a game definition cannot select another profile or elevate its permissions.

```json
{
  "schema": 1,
  "source": "perforce",
  "engines": { "unreal": { "root": "D:/Engines/UE_5.6" } },
  "effects": ["read", "write_scratch", "publish"],
  "stores": { "qa": { "allowedRoot": "D:/Jobs/Harbor/artifacts/qa" } }
}
```

In the v1 design, this worker can publish only to `qa` beneath that canonical root. An explicit profile denies effects and external roots it omits. Resolve and verify a store beneath the permitted root after resolving symlinks or reparse points. Provision exact bundle versions through the agent image or workstation installation; a reproduction uses the versions printed in the run record. The version printed by a game editor may describe several builds, so compare its build identity too.
