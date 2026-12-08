# From checkout to QA

For a starting file, copy [the Harbor example](../examples/project/Build.dh) into a game checkout as `Build.dh` and update the project path and map IDs. The `qa_build` workflow uses the installed Unreal tools. The `qa_scenes` workflow demonstrates offline validation of explicit selections. This guide also describes target user journeys for v1.0.

## Preview a local workflow

`darkhephy plan NAME` prints one operation per line. `darkhephy plan NAME --json` prints a single JSON object to stdout. Both commands accept `--file PATH` and default to `Build.dh`.

```json
{
  "workflow": "preflight",
  "engine_provider": "unreal",
  "host_target": "windows",
  "steps": [
    {"operation": "build_editor", "required_capabilities": ["editor_build"]},
    {"operation": "validate", "required_capabilities": ["asset_validation"]},
    {"operation": "test", "required_capabilities": ["automation_tests"]}
  ]
}
```

`workflow` is the requested built-in or custom workflow name. `engine_provider` is the provider ID from the engine declaration. `host_target` is `windows`, `linux` or `macos`, based on the host running the command. `steps` preserves execution order, including repeated operations. Each step names one operation and lists its required capability IDs. The `package` operation requires `development_package`.

For package steps with options, JSON also includes a `package` object. `scenes` is an ordered array of objects with `name` and `asset_id` strings, `boot` is one object with the same keys, and `strict` is a boolean. Omitted fields are left out of JSON, and bare package steps retain their original shape. The plain preview continues to print one operation per line.

`darkhephy check` validates all scene selections offline. `plan` binds and checks each step of the requested workflow against the provider's declared capabilities offline. Explicit scene selection requires `package_scene_selection`, an explicit boot scene requires `package_boot_scene`, and `strict = true` requires `strict_package`. The Unreal adapter currently supports project-default development packages. An unknown provider or missing capability produces a diagnostic on stderr and exits with status 2. `run` resolves the same plan before checking the installed engine and project or starting any operation.

## First package

From a fresh checkout with one discoverable UE project, run the following.

```sh
darkhephy init
darkhephy doctor
darkhephy run package
```

`init` scans the checkout for project descriptors, skipping generated, hidden and dependency directories. Exactly one match writes a relative path in a two-declaration `Build.dh`. Zero or several matches produce a list or guidance to run `darkhephy init --project Harbor/Harbor.uproject`. An existing definition is preserved. `doctor` identifies the engine build, editor, SDK, writable working area and source provider. It names each missing prerequisite and the configured search location. Engine/SDK installation belongs to workstation or agent provisioning.

`package` builds, cooks and stages everything needed for a local development package for the host desktop. The final line gives the product directory, manifest path and run ID. An artist can use that directory directly. `darkhephy plan package --target windows` previews which target and capabilities are needed. A Linux machine without a compatible Windows build toolchain receives an unsupported-target diagnostic before cooking.

## Daily work

| Intent | Command | What counts as success |
| --- | --- | --- |
| Check a proposed change | `darkhephy run preflight` | Editor builds, project validation passes, at least one smoke test runs and all selected tests pass |
| Iterate on tests | `darkhephy run test` | A usable editor is available, the resource's smoke suite runs, a JUnit report names each case |
| Bake lighting | `darkhephy run lightbake` | The declared scenes are baked in a disposable work area, validated, then exported as a change set with hashes for review |
| Produce a QA package | `darkhephy run qa_build --target windows` | Validation passes, only the accepted scene closure ships, the verified package is visible in the QA store |
| Reproduce a CI failure | `darkhephy run preflight --target linux` | Same checkout, provider versions, engine build, SDK and options yield the same work plan on an equivalent Linux host |

A local preflight includes dirty working files. Its report explicitly records a dirty input and disables cross-run reuse. For a CI Git change, check out the immutable commit (including LFS objects). For a Perforce shelf, provision a clean client at the recorded base and overlay the shelf in that disposable client. Run the same preflight. The report carries the base and change identity needed to reconstruct it. [Source ownership](providers.md)

## Ship a narrow package

The Harbor example binds `harbor` and `night` to Unreal maps. `darkhephy check` validates the two selections in `qa_scenes`. Today Unreal rejects that workflow at planning, and `qa_build` packages according to project settings. In the target strict packaging journey, the run emits the cooked inventory, including dependencies and engine startup assets. If another playable map is forced in by project packaging settings, strict mode fails before publication and names the unexpected map. The engineer can correct the project or explicitly include the map. A missing store credential, failed validation or incomplete upload leaves the package unpublished.

By default, running `package` writes only local products, and lighting leaves source assets untouched. The build server retains reports independently. A studio can opt into a protected source-write workflow to submit an already reviewed bake change set. This preserves a short path from “try this bake” to inspecting exactly which assets changed.

For a future shared QA drop with a directory store, mount the studio share at the declared store path on the protected worker, and grant that worker the publish effect. A developer can exercise the same definition against a private checkout and local directory. Packaging or writing a receipt to a disposable CI disk alone does not deliver a build to QA.

## Changing engines

Two projects may both implement the logical `harbor` and `night` scenes. In a future Unity project, replacing the engine block of the Harbor example would let the same `qa_scenes` workflow bind to Unity asset IDs.

```dh
engine unity {
  project = "HarborUnity"
  scenes = { harbor = "Assets/Scenes/Harbor.unity" night = "Assets/Scenes/Night.unity" }
}
```

The future Unity adapter would need to support scene selection, boot overrides and a qualified strict package verifier before `qa_scenes` can run. The engine change is a resource edit. Game content, editor installations and SDKs are prerequisites for their respective projects. Engine-specific steps such as `unreal.commandlet` intentionally constrain a pipeline to that engine. [Capability contract](engines.md)
