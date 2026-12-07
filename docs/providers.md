# Infrastructure providers and extension SDK

Providers translate typed operations into the systems a studio already runs. v1 ships a usable local path for every common workflow. A project needs only an engine declaration for local validation, testing and packaging. Providers are resolved from the pinned installation or agent profile when an operation actually needs them.

## Source control

| Provider | v1 read path | Write and maintenance path |
| --- | --- | --- |
| Git | Inspect the existing worktree, resolve HEAD and local modifications, identify submodule revisions, materialize an exact revision to a disposable worktree. Clone/fetch only when explicit provisioning owns checkout. | Branch, commit, tag and push belong to protected release/source operations in a later provider revision. Never pull into an active developer worktree. |
| Git LFS | Detect tracked patterns and verify required inputs are hydrated. An unresolved pointer names the path and fails preflight. A provisioned checkout may fetch LFS for the exact revision before execution. | Health checks and object verification precede publication. LFS upload follows the explicit protected write path. |
| Perforce | Inspect client/stream, resolve a submitted base, validate client view, materialize exact revisions and overlay a named shelf in an isolated client. Record shelf files/digests because a shelf number can be reused. | Later source-write provider opens/reconciles the approved file list, creates a changelist, shelves for review and optionally submits with protected credentials. |

When both Git and Perforce are detectable, require an explicit host source binding. A plain directory can run local read-only workflows with a scoped input inventory and `source.provider = directory`. Immutable-release or shelf workflows require a source provider with the corresponding capability. The CI checkout is authoritative. With an already populated worktree the default action is inspect. An unexpected base revision or stale shelf fails before engine execution.

## Stores, acceleration and services

| Family | v1 contract and reference implementation | Subsequent integrations |
| --- | --- | --- |
| Artifact store | `putVerified(manifest, key) → receipt`. Built-in directory store, including mounted shares that pass the commit/locking probe. Editor, game, server, QA and release products use typed manifests. | S3, Azure Blob, GitLab Packages, GitHub Releases, studio deploy/release services |
| Symbols | Enumerate symbols from build receipts and verify build IDs against the binary. v1 inventories and retains local symbol bundles separately from player packages. | SymStore/studio servers, verified upload, retention and authorized cleanup |
| Engine cache | Adapter can bind an existing UE DDC/Zen configuration and report cache identity and availability. Cache contents remain disposable. v1 uses the provisioned engine defaults. | Explicit generate, verify, upload and download for Zen, Unreal Cloud DDC or studio providers |
| Distributed builder | Local execution is the v1 default. Record compiler, acceleration provider identity and target limits. The builder receives a bounded build request. | FASTBuild, SN-DBS and Incredibuild after independent compatibility tests |
| CI reporter | Consume structured redacted events, JUnit and product manifests. v1 ships file/console outputs and reference jobs for five hosts. | Rich host-specific folding, nested blocks, warning annotations, build statistics and release reporting |

Publication computes the key from the store namespace, product type and manifest digest (including relative paths and sizes). Write blobs to private staging, verify every hash, then conditionally create the final manifest/receipt. Readers enumerate committed manifests only. A repeat with the same key returns the already verified receipt. A mismatch is a conflict. A directory store must support same-filesystem atomic visibility and cross-process exclusion; a mount that fails these probes cannot publish. Concurrent publishers race only on the commit marker. Recheck it after acquiring the lock. Recovery removes provider-owned orphan staging after a lease expires. A retry after a lost network response first reads the committed receipt. Never automatically repeat a submission with an uncertain outcome.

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

### Operator profile example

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

This worker can publish only to `qa` beneath that canonical root. An explicit profile denies effects and external roots it omits. Resolve and verify a store beneath the permitted root after resolving symlinks or reparse points. Provision exact bundle versions through the agent image or workstation installation; a reproduction uses the versions printed in the run record. The version printed by a game editor may describe several builds, so compare its build identity too.
