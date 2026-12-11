# The .dh language, edition 1

`Build.dh` is a project-owned, UTF-8 text format defined by Dark Hephy. This page describes the v1 language design. The sections on scene selection and verified publication describe current CLI behavior. CI wrappers may use their host's native format. The build file itself has a dedicated parser and a mandatory edition header.

Dark Hephy continues to accept format 1. New examples and definitions written by `darkhephy init` use format 2. See the [format 2 specification and migration guide](language-format-2.md#migrate-from-format-1).

## Grammar

```ebnf
file        = "format", "1", declaration, { declaration }, EOF ;
declaration = "engine", name, object
            | "store", name, object
            | "environment", name, "{", { environment_member }, "}"
            | "pipeline", name, "{", { selection }, step, { selection | step }, "}" ;
environment_member = "extends", "=", string
                   | ( "tool" | "sdk" ), name, "{", "version", "=", string, "}" ;
selection   = "environment", "=", string ;
step        = qualified, [ object ] ;
object      = "{", { name, "=", value }, "}" ;
value       = string | "true" | "false" | integer | array | object ;
array       = "[", [ value, { ",", value } ], "]" ;
qualified   = name, { ".", name } ;
name        = lower, { lower | digit | "_" } ;
lower       = "a" … "z" ;
digit       = "0" … "9" ;
integer     = [ "-" ], ( "0" | nonzero, { digit } ) ;
nonzero     = "1" … "9" ;
```

Whitespace and `#` line comments may appear between tokens. Strings use JSON double-quoted string escapes, including Unicode escapes, with valid Unicode scalar values after decoding. Newlines inside a string must be escaped. Integers fit signed 64 bits. Arrays have one element type as specified by the field. Object fields can appear in any order. Duplicate keys, trailing commas, unknown fields, overflow, invalid UTF-8 and unsupported editions are errors. A BOM at file start and CRLF or LF line endings are accepted. Declaration order has no effect on reference lookup. Steps execute in written order.

Exactly one engine selects an adapter by registered ID. Environment, store and pipeline names are each unique in their own namespace. Built-in workflow names are reserved for pipeline declarations. A step names an operation, never another pipeline. Edition 1 has no includes, interpolation, implicit environment expansion, loops, user functions or shell evaluation. The diagnostic for an unfamiliar qualified step names the missing provider or capability. Schema changes that would reinterpret a valid edition-1 file require an explicit new edition.

## Resources and bindings

| Declaration | Edition-1 fields | Resolution |
| --- | --- | --- |
| `engine unreal` | `project` required string, `scenes` and `suites` optional maps of logical names to strings, `bake_scenes` optional array of scene names | Paths resolve from the definition's directory. Scene and suite values are adapter-specific. An omitted smoke binding uses the adapter's documented smoke selection. |
| `store name` | `provider` required string and fields declared by that provider | Built-in `directory` requires `path`. Writes outside the project require a separately provisioned allowed root. Remote services use a named credential binding from host policy. |
| `environment name` | Optional `extends`, zero or more `tool` and `sdk` blocks | Inherit version requirements from a named environment or the symbolic engine default. |
| `pipeline name` | Optional `environment` selection and one or more operation invocations | Each name binds to a versioned catalog entry. An operation can consume prior typed output or synthesize prerequisites under its contract. |

Internal paths use forward slashes. A logical scene or suite resolves in the active engine resource. A scene list must be nonempty and contain distinct known names. An explicit `boot` scene must belong to the selected set. Unknown references carry a diagnostic at the offending string, including the available names. Binding values can change with the engine while pipeline steps remain stable.

### Environment declarations

```text
environment studio {
    extends = "engine.default"
    tool python {
        version = "3.13.2"
    }
    sdk studio_sdk {
        version = "2.4.0"
    }
}

pipeline build {
    environment = "studio"
    setup
    validate
    package
}
```

A pipeline selects `engine.default` when it omits `environment`. It can also select that name explicitly or reference a custom environment declared elsewhere in the file. A custom declaration can omit `extends` to declare only its own requirements. References can point forward, and inheritance must be acyclic.

Each tool or SDK requires one exact numeric `version` string with one to four unsigned 32-bit decimal components. Omitted trailing components are zero, so `"3.13"` and `"3.13.0"` are equivalent. Each tool or SDK name can appear once per kind within an environment. A requirement inherited from a custom parent must agree with any local pin of the same kind and name.

Environment selection applies to the entire pipeline, independently of setup. A pipeline can include one bare `setup` as its first operation. A setup-only pipeline is valid. The `environment` field can appear anywhere inside the pipeline and does not count as an operation.

`darkhephy check` accepts these declarations and checks references, setup placement and conflicts among custom version pins offline. Offline checking treats `engine.default` as symbolic. The Unreal adapter defines a [versioned default recipe](unreal-package-qualification.md#versioned-default-environment) which `darkhephy doctor NAME` inspects on a prepared host. [`plan NAME`](workflows.md#preview-environment-setup) previews the selected environment and any authorized preparation under `setup`. [`run NAME`](workflows.md#run-with-a-selected-environment) verifies the selected environment and can prepare missing custom dependencies during explicit setup. Use `extends = "engine.default"` when the custom environment should retain built-in requirements for the selected capabilities. The declaration selects versions independently of how the worker is prepared. `setup` is optional for an already prepared worker and authorizes preparation only through a matching operator grant. Pipelines using the implicit or explicit engine default without setup still support offline previews and retain legacy execution.

### Build and package specifications

```text
pipeline build {
    build { role = "editor" configuration = "development" }
    build { role = "program" target = "HarborTool" configuration = "development" }
    package { role = "game" target = "HarborAlternate" }
}
```

A named pipeline can contain bare `build` and `package` steps or give either step a block. Each step has its own options. The following fields take case-sensitive strings and may appear in any order, once per step.

| Field | Accepted values | Default |
| --- | --- | --- |
| `role` | `game`, `editor`, `client`, `server`, `program` | `game` |
| `target` | Exact Unreal target name matching `[A-Za-z_][A-Za-z0-9_]*` | Automatic selection |
| `configuration` | `debug`, `debuggame`, `development`, `test`, `shipping` | `development` |
| `platform` | `windows`, `linux`, `macos` | The desktop platform running Dark Hephy |

`darkhephy check` applies these rules offline. An explicit platform must match the host running the check. Editor and Program are build-only roles. Editor builds cannot use Test or Shipping. See the [Unreal adapter discovery matrix](unreal-target-discovery.md) for project and distribution checks. A package block can also include scene selection, boot and strict verification fields.

Named `doctor` and `plan` qualify each `build` step and each `package` step with an explicit build field against the selected Unreal root and project. This includes an explicit default such as `configuration = "development"`. The adapter reports missing evidence, unsupported variants and ambiguous targets with the requested variant and known alternatives. Omitting `target` allows automatic selection when the role has a unique target. An explicit name must match exactly one discovered target of the requested role, with evidence for the chosen configuration and platform. A misspelled name, conflicting rules or unsupported variant blocks the request. With an engine root available, a legacy bare package also stops when discovery reports ambiguous targets. A plan also reports the selected workflow's dependency readiness.

`run` executes qualified build and package steps with the resolved target, platform and configuration. The built-in `build` runs one default Game Development build for the native host. A user pipeline named `build` takes precedence. Program compilation requires a source-built Unreal distribution and a provisioned environment. Scene selection and strict verification require a qualified Win64 Launcher Game package with legacy Pak. On Launcher 5.9.0 final, a strict selected-scene package supports Development, DebugGame and Shipping. Boot verification supports Development and DebugGame. An ordinary Shipping package uses project packaging settings. See the [execution matrix](build-qualification.md) for demonstrated combinations.

### Package scene selection in the current CLI

The engine's `scenes` object maps user-defined identifiers to adapter asset ID strings. A `package` step may specify `scenes` as a comma-separated array of quoted logical names, `boot` as one quoted logical name from that array, and `strict` as a boolean. Each step keeps its own options and the scenes stay in the order written. The engine declaration can appear after its pipelines. See the [Harbor example](../examples/project/Build.dh).

`darkhephy check` validates these bindings without opening a project or loading an engine. [`plan` and `run`](workflows.md#preview-a-local-workflow) also require the selected adapter to support every requested option. Unreal supports bare development packaging using project settings. The [exact-build matrix](unreal-package-qualification.md#build-matrix) lists the qualified Win64 Launcher installations. Strict selected-scene Game packages use legacy Pak. Development and DebugGame can verify a boot override. Shipping supports strict inventory and publication with boot omitted.

### Publishing a verified package

```text
pipeline qa_drop {
  package { scenes = ["harbor"] boot = "harbor" strict = true }
  publish { to = "qa" }
}

store qa { provider = "directory" path = "artifacts/qa" }
```

Use this pipeline with an existing Unreal engine declaration that binds `harbor`. A publish step uses the nearest preceding package in the same pipeline. Unrelated steps between them leave the binding intact. A nearer bare or non-strict package makes the publication invalid, even when the pipeline has an earlier strict package. A strict verification failure stops the workflow before publication of that package. Earlier committed drops remain available.

Run `darkhephy check` to validate the definition and store bindings. Use `darkhephy plan qa_drop --json` to see the planned write and its one-based `package_step`, then `darkhephy run qa_drop` to package, verify and publish. The same pipeline runs with a [provisioned store path](providers.md#directory-qa-drops). Bare packages remain available through `darkhephy run package`.

## Planned v1 workflows and operation catalog

| Workflow | Expansion |
| --- | --- |
| `preflight` | `build { role = "editor" }`, `validate`, `test { suite = "smoke" }` |
| `build` | One Game Development build for the native host |
| `package` | `package` for development and the selected target |
| `test` | `test { suite = "smoke" }` |
| `lightbake` | `bake { kind = "lighting" }` using `engine.bake_scenes` |

The default target is the host desktop (`windows`, `linux` or `macos`). The planned `--target` option would select a game target for operations with a target dimension. Edition 1 has no implicit pipeline named `default`.

## Portable operation catalog

| Step | Fields and defaults | Required result |
| --- | --- | --- |
| `build` | `role`, `target`, `configuration` and `platform` as defined under [Build and package specifications](#build-and-package-specifications) | Build manifest for the role and target |
| `validate` | No fields | Diagnostics for the project's registered validators |
| `cook` | Optional `scenes`, optional `strict` (default `false`) | Cooked inventory with target and selection |
| `stage` | No fields | Runnable staged build for the selected target |
| `package` | Optional `scenes`, `boot` and `strict`, plus the same specification fields as `build` | Package manifest, inventory, product directory |
| `test` | `suite` defaults to `smoke` | JUnit cases and engine evidence, zero matching cases fails |
| `bake` | `kind` required (`lighting` or `navigation`), optional `scenes` defaulting to `bake_scenes` | Validated change set. Missing selection fails planning. |
| `publish` | `to` required, names a store | Verified immutable receipt for the nearest preceding package in this pipeline |

`strict = true` requires explicit scenes and a verifiable closure. Omitting scenes delegates selection to project settings. `stage` and `package` may generate their own prerequisites. They can reuse an earlier compatible build/cook in the same run when its receipt matches the project, role, target, configuration, engine build and content selection. Publication requires an earlier package step. Independent package steps each produce a distinct output. Edition 1 keeps branching, matrices and agent scheduling in the host CI.

## v1 compatibility fixtures

A valid file can place the store after a pipeline that refers to it. `pipeline check { validate test }` runs those steps in that order. `engine unreal { project = "a" project = "b" }` fails at the second key. `pipeline qa { publish { to = "qa" } }` with a valid store still fails because there is no package input. The formatter retains comments and the order of steps. Formatting twice must produce identical bytes. The CLI and editor share these fixtures.
