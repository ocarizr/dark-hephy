# Planning and executing a run

## Public command surface

Commands below are the v1.0 design. See the [workflow guide](workflows.md) for the current CLI. `--file PATH` selects a definition for `check`, `doctor`, `plan` and `run`. The default is `Build.dh` in the current directory. Relative declarations always use the definition directory. `--out DIR` on `run` selects a **new or empty** results directory relative to the current directory. The default is `.darkhephy/runs/<run-id>/` beneath the definition directory.

| Command | Observable behavior |
| --- | --- |
| `darkhephy init [--project PATH]` | Writes a minimal edition-1 definition after unambiguous discovery |
| `darkhephy check` | Parses and type-checks against installed declarative catalogs offline. Checks names and output flow. No engine launch or credential lookup. |
| `darkhephy doctor` | Performs read-only host, tool, project and provider probes. Prints the detected versions and actionable missing requirements. |
| `darkhephy plan NAME [--target T] [--json]` | Expands the selected workflow, resolves capabilities and outputs ordered steps and missing prerequisites. May read tool metadata. Prohibits game execution, checkout, writes and network mutation. |
| `darkhephy run NAME [--target T] [--out DIR]` | Replans current inputs, verifies runtime prerequisites and executes the accepted plan. Streams progress and returns the workflow result. |
| `darkhephy bootstrap` | Explicitly installs the matching signed tool/provider bundle to the user cache. CI may preinstall the same pinned bundle offline. |
| `darkhephy lsp` | Starts the shared language server over standard input/output. Logs go to standard error. |

## Current environment execution

The CLI replans at run time. Selected custom environments and explicit setup add an environment verification boundary before engine work. Plan checks capabilities and the relevant operator policy, reads dependency evidence and lists proposed preparation effects. The output and publication paths must pass containment checks before setup starts. Provisioning reloads the current grants per action, serializes writes per destination and verifies private output before committing it. The runtime reinspects the selected requirements and checks engine capabilities again before invoking a dependent step.

The run writes `environment.json` for an explicit setup or a custom environment, including preparation outcomes and inspections it reached. A prepared worker can run a custom workflow without setup. The child environment receives selected custom tool and SDK paths in `DARKHEPHY_TOOL_<NAME>` and `DARKHEPHY_SDK_<NAME>`. A failed or cancelled environment phase stops engine work and publication. A later run can reuse each dependency that was committed before the interruption. Engine processes already running can reach the next launch or step boundary before cancellation takes effect. Separate project checkouts are required for independent concurrent engine work. [Workflow guide](workflows.md#run-with-a-selected-environment) · [Qualification](environment-qualification.md)

## Current build and package execution

The language binds each build request to a typed role, configuration, platform and optional target name. Workflow planning resolves the exact variant against read-only Unreal evidence and inspects the requirements of the selected operations. A rejected variant stops before setup, dependent operations and run output creation. Preflight and bare Development packaging retain their original workflows.

Standalone compilation invokes UBT and verifies the manifest and matching target receipt. Ordinary packaging invokes UAT with separate stage and archive paths for explicit variants. Strict packaging runs its independent inventory and optional boot checks and supplies the verified stage to the nearest subsequent bound publish step. Publication checks the resolved variant and the qualified engine build, keys the drop by its verified identity and staged payload, and reuses a compatible receipt on replay. [Qualification matrix](build-qualification.md) · [Workflow commands](workflows.md)

## Planner and executor

The following planner and executor contract describes the v1.0 design.

1. Parse the file into a source-spanned syntax tree. Bind names and typed options. Preserve the source range of the recipe or user step that caused each generated requirement.
2. Resolve the one engine and the named stores against the installed bundle. Resolve logical scene and suite names. Read the active worktree's revision and host profile. Select an exact engine install by project association or a provisioned binding. Ambiguity lists candidates and fails.
3. Ask each adapter for supported operations and constraints on this host, game target, engine version and SDK. Expand prerequisites into a directed acyclic graph. Each edge is an order dependency or a typed product dependency. Deduplicate only equal prerequisite specifications. Detect cycles introduced by providers.
4. Validate all capabilities, target compatibility, effects, output containment and input edges before the first engine process. Print both the user step and its native implementation in `plan`. A planner failure identifies the field, required capability and detected host.
5. Execute ready nodes in stable order on one agent. v1 serializes engine operations on a project. A build tool may parallelize its own compilation. Acquire an exclusive OS-backed workspace lease before using engine scratch paths. Two CLI runs against the same physical project fail fast with the holder's run ID. Different checkouts can run in parallel.
6. After each process, validate its exit status **and** semantic evidence. For example, a missing JUnit file, zero matching tests or a missing package inventory fails the step even after a zero exit. Publish products only after verifying their manifests.

An invocation carries an executable identity, an argument vector, a working directory, a bounded environment, a timeout and declared writable roots. The OS layer implements Unicode path handling, quoting, signals and process-tree cleanup. Windows batch launchers use one audited adapter for Epic's installed scripts, with fixture coverage for spaces and shell metacharacters. Reject arguments that the launcher cannot represent literally. Repository text never becomes arbitrary shell code.

## Identity and reproducibility

The logical plan digest is SHA-256 over canonical UTF-8 JSON with lexicographically sorted object keys, normalized relative paths, arrays in semantic order and integers rendered in decimal. Include edition, expanded typed steps, logical bindings, target/configuration and exact CLI/adapter versions. Separately record the **execution fingerprint** with engine build identity, SDK/tool versions, project revision, overlays, material input settings, target and the logical digest. Store host paths, run IDs, timestamps and CI URLs in execution metadata outside the logical digest. CI decoration cannot change the logical plan.

A declared project dependency must be fingerprinted before any cross-run cache can reuse a product. v1 permits within-run prerequisite reuse and native engine caches. It ships without cross-run reuse of completed workflow nodes. A dirty tree is labeled local-only. An engine cache hit never substitutes for manifest or test validation. Product byte identity is measured independently on clean equivalent agents, with exceptions for signed or timestamped formats recorded by target.

Capture source identity before creating report or engine output files. Exclude framework-owned scratch, active report paths, generated engine directories and declared store roots from **untracked** input discovery. An existing tracked input inside a planned output root is a configuration error. Include actual content hashes of dirty files and shelf overlays; a boolean dirty flag alone cannot distinguish two developer runs. Revalidate the input snapshot before publishing. If a developer edits a material input while a job is running, keep the local evidence and mark the product ineligible for publication.

## Failure and results

A run moves through `planned → running → succeeded | failed | cancelled`. Nodes start `pending`, become `running`, then `succeeded`, `failed` or `cancelled`. Unstarted work becomes `skipped` on termination. On first failure stop scheduling, reap children and retain logs. On cancellation request a graceful process-tree shutdown, then terminate surviving children after the host's bounded grace period. Interrupted or partial files stay under staging. Startup treats a journal without a terminal entry as interrupted. A new run gets a new ID and never silently continues a previous submit or publication.

| Exit | Meaning | Typical action |
| --- | --- | --- |
| 0 | Accepted success | Use the reported products |
| 1 | Task, validation or test failed | Open the failing step and its engine log |
| 2 | Invalid invocation, definition or unsupported capability | Fix the cited field, target or workflow |
| 3 | Missing tool, inaccessible binding, workspace lock or infrastructure failure | Repair the host or retry on a clean agent |
| 130 | Cancellation acknowledged | Inspect partial logs and reschedule if appropriate |

Once a results directory is claimed, create `run.json`, `events.ndjson`, `logs/` and `tests/`. Write a terminal `run.json` by atomic replacement. A failure before the directory can be claimed reports to standard error and preserves any existing contents. Streaming events include schema, run ID, monotonic sequence, step ID, severity, event type and message. Tests write `tests/junit.xml` when case evidence exists. Package products live under `products/<step-id>/` alongside a manifest of relative paths, sizes and SHA-256 digests. Reject absolute paths, path traversal, case collisions on target filesystems and symlink escapes in a product manifest. Keep credentials out of files and redact their material from child output before persistence.

Example terminal record (digests abbreviated for display):

```json
{
  "schema": 1,
  "runId": "run-104",
  "workflow": "preflight",
  "status": "failed",
  "exitCode": 1,
  "planDigest": "sha256:8c…",
  "executionFingerprint": "sha256:40…",
  "source": { "provider": "git", "revision": "693bf8…", "dirty": false },
  "steps": [
    { "id": "s1", "operation": "build", "status": "succeeded" },
    { "id": "s2", "operation": "validate", "status": "failed", "log": "logs/s2.log" },
    { "id": "s3", "operation": "test", "status": "skipped" }
  ]
}
```

Diagnostics carry a stable code, severity, source URI, range, step ID where available, message and suggested fix. The CLI displays one-based line and column. The editor converts spans to the negotiated LSP position encoding. CI adapters consume events after redaction. Output transport or report collection errors remain visible alongside the original task failure.
