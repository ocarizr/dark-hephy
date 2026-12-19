# The .dh language, edition 2

This is the specification for format 2. Dark Hephy 0.3.2 added CLI support for format 2 literals and explicit references. Dark Hephy 0.3.3 adds namespace-aware binding and reference diagnostics for format 2. The [edition 1 guide](language.md) documents the earlier syntax. Dark Hephy 0.3.4 uses format 2 for new scaffolds, examples and walkthroughs. Dark Hephy 0.3.7 adds [lexically scoped variables and local modules](#variables-and-modules). Dark Hephy 0.3.8 adds typed parameter defaults and reads in compatible fields. Dark Hephy 0.3.9 adds external parameter sources and named secret stores. Dark Hephy 0.3.10 adds string templates.

## Edition selection

A definition starts with a mandatory `format 1` or `format 2` header after any initial BOM, whitespace and comments. The header selects the grammar for the whole file. A reader must reject a missing, malformed or unsupported header at the header, before processing declarations. Readers that implement format 2 must continue to interpret format 1 with its existing parser, binding rules and defaults. There is no edition inference or fallback. Changing the header alone does not migrate a file. The [Harbor definitions](#equivalent-harbor-definitions) show the required value changes.

The format 2 field set and workflow behavior below are based on the shipped 0.3.0 parser, model and CLI binding. Format 2 changes the spelling of typed values while retaining workflow defaults and validation. Paths, version pins, asset IDs and exact engine target names remain strings. Closed enum members and registered provider IDs are bare identifiers. References to resources declared in the definition use `@`.

## Implementation ownership

Syntax reads the definition and module grammar and supplies AST nodes and source spans. Language projects those nodes into a definition as they arrive, preserving the first diagnostic when a declaration and later syntax both have errors. Language then resolves imports, validates defaults, applies external inputs, binds each lexical scope and resolves deferred field reads. Build-context reads that need planning remain typed in the bound definition. The operator profile reader validates the separate schema 1 grant document.

## Migrate from format 1

Change the header to `format 2` and update the values according to their field type.

| Field or value | Format 1 | Format 2 |
| --- | --- | --- |
| Store provider | `provider = "directory"` | `provider = directory` |
| Build or package enum | `role = "game" configuration = "shipping" platform = "windows"` | `role = game configuration = shipping platform = windows` |
| Environment inheritance and selection | `extends = "engine.default"` and `environment = "studio"` | `extends = @engine.default` and `environment = @studio` |
| Package scene selection and boot | `scenes = ["night", "harbor"] boot = "harbor"` | `scenes = [@night, @harbor] boot = @harbor` |
| Publication destination | `publish { to = "qa" }` | `publish { to = @qa }` |
| Paths, asset IDs, version pins and exact target names | `target = "HarborGame"` | `target = "HarborGame"` |
| Booleans | `strict = true` | `strict = true` |

Keep declaration names bare and keep pipeline steps and scene arrays in their original order. Forward references are allowed. The field determines whether a reference names an environment, scene or store. In quoted strings, escape a literal `${` as `\${`.

Run `darkhephy check`, then compare `darkhephy plan WORKFLOW --json` for both definitions on the same worker. Check the selected environment and target, scene order, boot scene and resolved store path. Use the same definition directory so relative paths resolve to the same locations. The [paired Harbor examples](#equivalent-harbor-definitions) show a complete migration.

Format 1 remains supported with its original syntax and defaults. Use Dark Hephy 0.3.3 or later for the current format 2 binding behavior. Versions 0.3.0 and 0.3.1 only accept format 1. Migrating changes the definition syntax. The [build and package matrix](build-qualification.md) and [directory store policy](providers.md#directory-qa-drops) still govern worker capabilities and publication. Strict inventory and boot require a qualified Win64 legacy Pak workflow, and Shipping supports strict inventory and publication with boot omitted.

## Grammar

In this EBNF, quoted text denotes literal source text. Lexical productions begin at `identifier`.

```ebnf
file          = "format", "2", declaration, { declaration }, EOF ;
declaration   = engine | store | environment | pipeline | import | variable | parameter
              | secret_store | secret ;
module_file   = "format", "2", { import | variable | export }, EOF ;
import        = "import", string, "as", identifier ;
variable      = "let", identifier, "=", initializer ;
export        = "export", variable ;
parameter     = "parameter", identifier, "{", parameter_field, { parameter_field }, "}" ;
parameter_field = "type", "=", identifier | "default", "=", initializer
                | "source", "=", "env", "(", string, ")" ;
secret_store  = "secret_store", identifier, "{", "provider", "=", identifier, "}" ;
secret        = "secret", identifier, "{", "store", "=", reference, "}" ;
consume       = "consume_secret", "{", "input", "=", reference, "}" ;
initializer   = template | boolean | integer | identifier | reference | variable_ref ;
string_value  = template | variable_ref ;
enum_value    = identifier | variable_ref ;
ref_value     = reference | variable_ref ;
bool_value    = boolean | variable_ref ;
variable_ref  = "$", identifier, [ ".", identifier ] ;
engine        = "engine", identifier, "{", { engine_field }, "}" ;
engine_field  = "project", "=", string_value
              | "scenes", "=", "{", { identifier, "=", string_value }, "}" ;
store         = "store", identifier, "{", { store_field }, "}" ;
store_field   = "provider", "=", identifier | "path", "=", string_value ;
environment   = "environment", identifier, "{", { env_member }, "}" ;
env_member    = "extends", "=", ref_value
              | ( "tool" | "sdk" ), identifier, "{", "version", "=", string_value, "}" ;
pipeline      = "pipeline", identifier, "{", { selection | variable }, step,
                { selection | variable | step }, "}" ;
selection     = "environment", "=", ref_value ;
step          = "setup" | "validate" | "test"
              | "build", [ "{", { build_field }, "}" ]
              | "package", [ "{", { build_field | package_field }, "}" ]
              | "publish", "{", "to", "=", ref_value, "}" | consume ;
build_field   = ( "role" | "configuration" | "platform" ), "=", enum_value
              | "target", "=", string_value ;
package_field = "name", "=", string_value
              | "scenes", "=", ref_array | "boot", "=", ref_value
              | "strict", "=", bool_value | "archive", "=", "zip" ;
ref_array     = "[", [ ref_value, { ",", ref_value } ], "]" ;

identifier    = lower, { lower | digit | "_" } ;
reference     = "@", ( identifier | "engine.default" ) ;
boolean       = "true" | "false" ;
integer       = [ "-" ], ( "0" | nonzero, { digit } ) ;
lower         = "a" … "z" ;
digit         = "0" | nonzero ;
nonzero       = "1" … "9" ;
string        = '"', { string_char | escape }, '"' ;
template      = '"', { string_char | escape | placeholder }, '"' ;
placeholder   = "${", identifier, [ ".", identifier ], "}" ;
escape        = "\", ( '"' | "\" | "/" | "${" ) ;
```

The input must be UTF-8 with valid Unicode scalar values. An optional UTF-8 BOM is permitted at the beginning of the file. ASCII space, tab, LF, CRLF and `#` comments through the end of a line may separate tokens. Whitespace and comments cannot occur inside a lexical token. Identifiers and numeric tokens use maximal matching and require a boundary before an adjacent identifier character. Tokens and names are case-sensitive. A reference is a single token. `@engine.default` is the only dotted reference. Fields and scene map entries are separated by token boundaries, with commas used only between array elements. Trailing commas are errors. A supplied scene list must contain at least one element. An empty list is diagnosed at its opening bracket.

A `string_char` is an unescaped Unicode scalar other than a double quote, backslash or U+0000 through U+001F. A raw dollar immediately followed by a source `{` is also excluded. The `\"`, `\` and `\/` escapes decode to double quote, backslash and slash. Strings cannot span lines, and other escapes, including JSON `\n` and `\u`, are errors. Integer literals are base 10 and must fit signed 64 bits. There is no unary plus, separator or leading zero on a multi-digit integer. Integer literals are accepted in variable initializers and parameter defaults. The edition number is a header token, and a version pin such as `"3.13.2"` is a string. The boolean literals are bare `true` and `false`. Bare identifiers in enum and provider positions are interpreted only in the field's domain. An identifier spelling such as `test` is allowed in a declaration name where the namespace permits it.

### String templates

Use `${name}` or `${alias.name}` inside a quoted template to render a public value. Templates are valid in `let` initializers, `string` parameter defaults, and the string-valued fields `engine.project`, `engine.scenes` asset IDs, directory store `path`, environment requirement `version`, build or package `target`, and `package.name`. Imports and `env("NAME")` require literal strings. Provider IDs, resource references and other structural fields use their original grammar. Operator profile values and provider identities have no template evaluation.

Each placeholder uses the lexical scope of the template. A pipeline-local name shadows an entry global. A global used from a pipeline still resolves its own placeholders in the entry scope. An imported template uses its declaring module's scope. Qualified reads can access only exports. Forward references work in templates, and placeholders participate in cycle checks, including those in overridden defaults.

| Public type | Rendered text |
| --- | --- |
| `string` | The exact value, including empty text |
| `boolean` | `true` or `false` |
| `integer` | Signed base-ten digits with no leading zeros or plus sign |
| `role`, `configuration`, `platform` | The canonical lowercase domain member, such as `game`, `development`, or `windows` |
| `store`, `environment`, `scene` | Rejected. Use a typed reference or read in the corresponding field. |
| Secret input | Rejected. Use an operator-approved `consume_secret` step. |

A template produces a string. Its field validates the resulting text under the existing rules, including target syntax, version pins and directory-store authorization and containment. When `check` lacks a required public input, it still validates the template's syntax, scope and types and defers checks that need the concrete text. Plan, named doctor and run use the effective public input values. Format 2 named doctor JSON includes the authorized path for each selected publication.

Adjacent placeholders are allowed. A placeholder requires a nonempty identifier or a single alias and identifier, with no spaces, and a closing brace. Malformed placeholders and lookup errors point to the original dollar byte, including when the template is in an imported file.

Write `\${` to include a literal dollar and opening brace. Escapes and placeholders are recognized in one left-to-right pass. Decoded escapes and inserted text are never rescanned. A dollar without an immediately following opening brace is ordinary text. The definition never evaluates shell expressions. Text from CLI inputs and explicitly named environment variables can contain marker-shaped text and stays literal when inserted.

| Source string | Result, given `let build = 42` |
| --- | --- |
| `"out/\${build}"` | `out/${build}` |
| `"out/\\\${build}"` | `out/\${build}` |
| `"out/$build"` | `out/$build` |
| `"out/${build}"` | `out/42` |
| `"out/\\${build}"` | `out/\42` |

## Variables and modules

Declare immutable values with `let name = value` or an entry-level parameter. Use `$name` for an unqualified read and `$alias.name` for a module export. Each reference is one token.

- A top-level `let` in the entry file defines a global. A `let` in a pipeline belongs to that pipeline. A pipeline looks up an unqualified name in its locals first, then in the entry globals. Each initializer uses the scope of its declaration, so a global referenced from a pipeline still binds its own initializer in global scope. Parameters live in the entry's global scope with top-level `let` declarations. A pipeline local can shadow either kind of global.
- A module begins with `format 2` and contains only top-level `let`, `export let` and `import` declarations. Its unqualified references bind to its own variables. A `let` is private to the module. `export let` makes that variable accessible to importers through the alias they declared.
- `import "path/to/name.dh" as alias` belongs at the top level of the entry file or a module. The path is local, relative to the importing file's directory. Paths are resolved to canonical files, so distinct aliases for the same file share one module. The alias is visible in its declaring file, including its pipelines if it is the entry file. A module's imports are available to its own initializers.
- Variables and module aliases have separate case-sensitive namespaces. A binding name must be unique within its own scope, and an import alias must be unique within its file. Variables and imports may be referenced before their declarations. Unknown names and aliases, private access, missing modules and cycles are errors.

Save these files together and run `darkhephy check` from the directory containing `Build.dh`.

`defaults.dh`

```text
format 2
export let label = $default_label
let default_label = "Development"
```

`Build.dh`

```text
format 2
import "defaults.dh" as defaults
let label = $defaults.label
let project_label = $label

engine unreal { project = "Game.uproject" }

pipeline smoke {
    let chosen_label = $label
    let label = "Smoke"
    validate
}

pipeline qa {
    let chosen_label = $label
    validate
}
```

`project_label` and the `qa` pipeline's `chosen_label` bind to `"Development"`. The `smoke` pipeline's `chosen_label` binds to `"Smoke"`. The check resolves and validates every initializer offline, including private helpers and declarations with no references.

## Typed parameters and field reads

```text
parameter flavor {
  type = configuration
  source = env("DARKHEPHY_INPUT_FLAVOR")
  default = development
}
parameter destination { type = store default = @qa }
parameter level { type = scene }
```

Each parameter requires a `type` and accepts one `source` and one `default` in any order. A default may use a literal, an entry binding such as `$fallback`, or a module export such as `$defaults.flavor`. Forward references are allowed. A cycle involving any combination of parameter defaults and `let` initializers is an error, including when an override is present.

The CLI binds each declared public parameter once per invocation. Repeat `--input NAME=VALUE` for explicit values. Explicit CLI or CI arguments take precedence over a declared `env("NAME")` value, followed by the default. The environment binding uses the named worker variable. A present empty value is an empty string and fails for other types. Invalid values, repeated names and unknown names fail. Without a default, an absent input fails on `doctor`, `plan` and `run`, even when unused.

`check` validates the declaration graph, field types and rules it can decide offline. It uses defaults and any explicitly supplied `--input` options. Environment reads and checks that need a missing value are deferred. Supply identical arguments and public environment values to workflow `doctor`, `plan` and `run` to get the same binding.

Arguments and environment values are already text. Pass strings as the actual text, booleans in lowercase, base-ten signed integers within range, canonical lowercase build enum members and resource references with the leading `@`. For example, pass `--input flavor=shipping --input 'destination=@qa'`. The first `=` separates the name from the value. See [CI trigger inputs](ci.md#trigger-inputs) for wrapper quoting.

| Type | Literal form |
| --- | --- |
| `string` | Quoted text, for example `"HarborGame"` |
| `boolean` | `true` or `false` |
| `integer` | Signed 64-bit decimal, for example `-1` |
| `role`, `configuration`, `platform` | Bare member of the named build enum, for example `game`, `development`, or `windows` |
| `store`, `environment`, `scene` | A resource reference in the named namespace, for example `@qa` |

A `let` infers its type from its literal or takes the type of the referenced binding. An untyped bare enum initializer must belong to exactly one build enum. An untyped `@name` must identify exactly one resource among stores, environments and scenes in the entry definition. Modules use those same resource namespaces for resource literals and resolve variable names within their own lexical scope. An unknown or ambiguous initializer fails at its literal. Use a typed parameter when a name exists in more than one resource namespace. For example, with both a store and a scene named `qa`, `type = store default = @qa` selects the store. A later read of that parameter retains the store kind in every context. Operation names, pipeline names, provider IDs and secret aliases do not participate in type inference.

A field read must match the field's type. A string holding `"development"` cannot fill a configuration field. A `scene` cannot fill a `store` field. Paths, scene asset IDs, version pins and explicit target names accept strings and retain their validation and path roots. Store and engine provider IDs, declaration names, import paths and other syntax keywords use their literal forms. The current field catalog has no integer fields.

In `package.scenes`, combine literal scene references and scene reads in a single array, for example `[@night, $harbor_scene]`. The array preserves order and rejects duplicate bound scenes. Every entry must be a scene. Array-valued variables, defaults and whole-array substitution are unsupported.

### Package and publish using an imported default

Copy [Build.dh](../examples/typed-parameters/Build.dh) and [defaults.dh](../examples/typed-parameters/defaults.dh) to the same directory above a Harbor project with the two declared maps. Adjust `project_path` and the asset IDs for your project. The imported `development` member supplies `$flavor`. You can use the same bare member as a literal default. The package selects Night then Harbor, boots Harbor and verifies the package using the pipeline-local `$verify`. Publication uses the store default `@qa`.

Run `darkhephy check`. On a qualified Win64 Launcher installation, run `darkhephy plan qa_drop --engine UE_ROOT --json` and `darkhephy run qa_drop --engine UE_ROOT`. Supply your actual engine root. The example publishes to the relative `artifacts/qa` store under the definition directory. The usual adapter qualification and operator authorization rules apply.

### Share one typed pipeline across workers

The [Harbor QA worker example](ci.md#typed-harbor-qa) uses an imported configuration default, a pipeline-local target binding, a typed store reference and a destination rendered from a declared environment input and an integer CLI input. Both Development and Shipping use the same named pipeline. Supply the same public inputs to named doctor, plan and run.

### Publish to a branch and build directory

Copy the [interpolated drop definition](../examples/interpolated-drop/Build.dh) above a Harbor project with the declared map, or adjust the project path and map for your project. The directory store resolves `artifacts/${branch}/${build_number}` relative to the definition. Set `DARKHEPHY_INPUT_BRANCH` on the worker or use `--input branch=preview`. The example defaults to branch `local` and build number `1`.

On a qualified Win64 Launcher installation, use the same inputs and engine root for plan and run. The package name resolves to `Harbor-Win64-Development-42`. The run verifies the selected scene before publishing under `artifacts/preview/42`. The directory still needs to satisfy the operator's store grant when a profile is active.

```text
darkhephy check --input branch=preview --input build_number=42
darkhephy plan qa_drop --engine UE_ROOT --input branch=preview --input build_number=42 --json
darkhephy run qa_drop --engine UE_ROOT --input branch=preview --input build_number=42
```

### Package artifact names

In format 2, `package.name` accepts a quoted filename stem, a direct string read such as `$label`, or a quoted template. For the HarborGame project, `name = "${project}-${platform}-${configuration}-${build_number}"` resolves to `HarborGame-Win64-Development-42` with `build_number` set to 42. A template can combine contextual reads with local, global, imported and parameter values. Public input precedence applies to declared environment sources, CI and `--input`.

Read build-context values directly in `package.name` with `$name` for a string read or `${name}` for interpolation. Each read uses the package that contains it. A public or secret definition with the same unqualified name makes the read ambiguous in this field. Existing definitions and references elsewhere retain their usual scope. A qualified reference such as `${labels.project}` continues to resolve to the module member.

| Name | Type | Value |
| --- | --- | --- |
| `project` | String | Project descriptor filename stem, such as `HarborGame`. |
| `engine` | String | Engine display name `Unreal`. |
| `engine_version` | String | Major, minor and patch from the selected engine's `Build.version`, such as `5.9.0`. |
| `target` | String | Qualified Unreal target for this package. A bare package can read it when engine and project metadata identify the target. |
| `role` | String | Resolved role, such as `Game`, `Client` or `Server`. |
| `platform` | String | Native build platform `Win64`, `Linux` or `Mac`. |
| `configuration` | String | Resolved configuration, such as `Development`, `DebugGame` or `Shipping`. |
| `revision` | String | Readable project Git HEAD object ID or the decimal changelist of a verified Perforce project snapshot. |
| `changelist` | Integer | Submitted changelist of a verified Perforce project snapshot. |

`check` validates the field, its types and the available filename components. It can accept required inputs and build-context reads that will be resolved later. Named `doctor`, `plan` and `run` resolve the selected package using their supplied inputs and available metadata. For a verified Perforce project, `revision` supplies the decimal changelist as a string. If a requested value is unavailable, the diagnostic identifies the read. Project source facts are independent of the Epic engine revision and engine changelist. [Perforce source identity](perforce-source.md)

The resolved name must be one portable filename stem. Dark Hephy rejects empty names, path traversal and separators, invalid or reserved Windows names, trailing dots or spaces, control characters, unresolved interpolation and direct or indirect secret reads before package or publication effects.

Omitting the name uses the qualified project target when one is selected, or the project stem for a project-default package or stock engine target. Defaults append the native platform and configuration. The Game, Client and Server stems can be `HarborGame-Win64-Development`, `HarborGameClient-Win64-Development` and `HarborGameServer-Win64-Development`. The Editor product convention uses `HarborGameEditor-Win64-Development`. Editor remains build-only. The fallback appends a role suffix only when needed. An explicit target keeps its exact spelling.

JSON plans and named doctor reports show the stem in `package.name` and `publish.name` where applicable. Run reports record it in `package-result.json` for ordinary packages or `inventory.json` for selected-scene packages. Providers own their output extensions. Upgrading a format 2 definition adds naming evidence while preserving Unreal output filenames, immutable content keys, directory drop paths and historical receipt bytes. Format 1 retains its existing behavior.

### Export a verified package as ZIP

Set `archive = zip` in a format 2 package with `strict = true` and explicit scenes. The [interpolated drop example](../examples/interpolated-drop/Build.dh) requests the export and publishes the staged files to a directory store. Either action can be used on its own. The [Win64 strict package matrix](content-qualification-acceptance.md#live-package-matrix) covers both Pak and IoStore on UE 5.9.0. Boot has its own eligibility checks.

`plan --json` and named `doctor --json` show `package.archive.format` and `package.archive.path`. That path is relative to the package step. With an output directory of `run`, the first package in the interpolated example with build number 42 writes `run/step-1/exports/Harbor-Win64-Development-42.zip`. The run prints an `export_zip` JSON event with the package step, full path, archive bytes, archive SHA-256 and original content SHA-256. [Verified ZIP exports](providers.md#verified-zip-exports)

## Secret stores and inputs

Declare a named `secret_store` with provider `azure_key_vault` or `aws_secrets_manager`. Declare a `secret` that points to one store, then reference that secret input from a `consume_secret` step. These aliases allow forward references and have their own namespaces. One workflow can consume several declared inputs, once per input. See the [operator guide and examples](secret-stores.md) for pinned grants, identity and runtime behavior.

## Declarations and field types

A valid entry file contains exactly one engine and may contain any number of stores, environments, pipelines and parameters. A declaration introduces its name without `@`. For example, `store qa` introduces a store, `scenes = { harbor = ... }` introduces a scene alias, and `publish { to = @qa }` uses the store. The name after `engine` selects a registered adapter and introduces no referenceable alias. A step names an operation in the shipped catalog.

| Declaration or field | Format 2 type and rule | 0.3.0 format 1 spelling and retained default |
| --- | --- | --- |
| `engine <provider>` | Required bare registered engine adapter ID. The shipped CLI registers `unreal`. | Same spelling. |
| `engine.project` | Required nonempty string. Relative project paths resolve from the definition directory. | Same spelling. |
| `engine.scenes` | Optional object. Each key declares a scene alias and each value is a quoted adapter asset ID. | Same spelling. Omitted or empty gives no aliases. |
| `store <name>.provider` | Required bare registered store provider ID. The shipped CLI recognizes `directory` and `http` for packages. UGS uses [dedicated Perforce publication steps](ugs-perforce-publication.md). | Quoted `"directory"`. |
| `store <name>.path` | Required nonempty string for `directory`. Relative paths resolve from the definition directory. | Same spelling. Operator policy still governs allowed destinations. |
| `store <name>.transfer` | Optional bare `copy` (default) or `move` for verified ZIP publication. | Unavailable. |
| `store <name>.latest` | Optional boolean literal. `true` advances the shared folder's latest pointer for new verified ZIP drops. Defaults to `false`. | Unavailable. |
| `store <name>.endpoint`, `method` | Required for `provider = http`. Use a literal HTTPS URL and bare `post` or `put`. | Unavailable. |
| `store <name>.authorization` | Optional `@secret_input` for a pinned HTTP bearer credential. | Unavailable. |
| `store <name>.body`, `file_field`, `metadata_field`, `encoding` | Configure scalar JSON properties and a streamed multipart file or JSON base64 property. Omit these fields for raw ZIP. [HTTP wire shapes](providers.md#http-artifact-publication) | Unavailable. |
| `store <name>.headers`, `digest_header`, `size_header` | Optional public request headers and names for the remote digest and size confirmation headers. | Unavailable. |
| `store <name>.credential` | Optional `@secret_input` for an explicitly authenticated UNC archive store. Requires a matching operator store grant and version-pinned SMB secret grant. | Unavailable. |
| `environment <name>.extends` | Optional environment reference, including `@engine.default`. | Quoted environment name or `"engine.default"`. Omitted means no parent. |
| `environment <name>.tool <name>`, `environment <name>.sdk <name>` | Zero or more named requirements. Each block requires one quoted `version` with one to four dot-separated unsigned 32-bit decimal components. | Same spelling. Omitted trailing components are zero, so `"3.13"` and `"3.13.0"` pin the same version. |
| `pipeline <name>.environment` | Optional environment reference, including `@engine.default`. May appear anywhere in the pipeline and applies to all steps. | Quoted environment name or `"engine.default"`. Omitted selects the engine default. |
| `pipeline <name>` steps | One or more invocations in written order. | Same order and minimum count. |

The catalog below covers the shipped user-pipeline operations. The type column shows literal syntax. Compatible values can also come from the field reads described above. A bare `build` or `package` is equivalent to one with an empty block.

| Operation or field | Format 2 type and rule | 0.3.0 format 1 spelling and retained default |
| --- | --- | --- |
| `setup` | Bare operation. If present, it occurs once as the first step. A setup-only pipeline is valid. | Same spelling and placement. The pipeline's environment applies with or without setup. |
| `validate`, `test` | Bare operations. The adapter supplies its validation and smoke test behavior. | Same spelling. |
| `build.role`, `package.role` | Bare enum member `game`, `editor`, `client`, `server` or `program`. Editor and Program are build-only. | Quoted member. Defaults to Game. |
| `build.configuration`, `package.configuration` | Bare enum member `debug`, `debuggame`, `development`, `test` or `shipping`. Editor builds reject Test and Shipping. | Quoted member. Defaults to Development. |
| `build.platform`, `package.platform` | Bare enum member `windows`, `linux` or `macos`. An explicit value must match the host desktop platform. | Quoted member. Defaults to the host desktop platform. |
| `build.target`, `package.target` | Optional quoted exact Unreal target name matching `[A-Za-z_][A-Za-z0-9_]*`. | Same spelling. Omitted selects the target automatically under adapter rules. |
| `package.name` | Optional filename stem as a literal, string read or template. | Available in format 2. |
| `package.scenes` | Optional ordered, nonempty array of distinct scene references. | Array of quoted scene aliases. Omitted delegates selection to project settings. |
| `package.boot` | Optional scene reference that must also occur in this package's explicit `scenes` array. | Quoted scene alias. Omitted leaves the boot map unoverridden. |
| `package.strict` | Optional boolean. `true` requires explicit `scenes` and requests verification. | Same spelling. Omitted requests no strict verification. |
| `package.container` | Optional bare `project`, `pak` or `iostore`. The default respects project settings. | Unavailable. |
| `package.content_policy` | Optional named policy reference or typed policy input. Requires strict package verification and explicit scenes. | Unavailable. |
| `package.archive` | Optional literal `zip` in format 2. Requires `strict = true` and the usual strict package eligibility. | Omitted by default. |
| `publish.to` | Required store reference. Publish consumes the nearest preceding package in the same pipeline, which must have `strict = true`. | Quoted store name. No default. |
| `publish.archive` | Optional bare `zip`. The nearest preceding strict package must also declare `archive = zip`. Omitting this field selects directory-tree publication. | Unavailable. |

Declaration and field order have no effect on binding. Pipeline step order and scene array order are preserved. Built-in workflow lookup is unchanged. `preflight`, `validate`, `test` and `package` are built-in workflow names, and `lightbake` is reserved. A declared pipeline named `build` overrides the built-in one-step Game Development build. Built-in `preflight` runs the internal Editor build, then validation and the adapter smoke test. Built-in `validate`, `test` and `package` each run their corresponding step. There is no implicit `default` workflow.

The current parser and binder cover the fields and steps above. Its definition strings accept the three escapes for double quote, backslash and slash, and interpolation markers in format 1 strings are ordinary text. Its format 1 grammar does not accept scalar integer fields. The broader edition 1 design describes `engine.suites`, `engine.bake_scenes`, `test { suite = ... }`, separate `cook`, `stage` and `bake` operations, qualified adapter step names and other providers. These remain future designs outside this format 2 catalog. `build_editor` is an internal `preflight` operation.

Offline binding checks types, references and build option combinations. Engine target discovery, asset existence, installed capabilities and store destination policy still apply at their existing stages. For example, a valid platform enum spelling does not establish that the adapter can execute on that platform. See the [build qualification matrix](build-qualification.md) and [directory store policy](providers.md#directory-qa-drops).

## Name and type resolution

1. Collect declarations before resolving references, so forward references are valid. A file has separate case-sensitive namespaces for stores, environments and pipelines. The single engine owns a scene namespace. Each environment has separate tool and SDK name namespaces. Registered provider IDs, operation names and enum members have their own domains.
2. The field determines the expected reference kind. `publish.to` looks in stores, `package.scenes` and `package.boot` look in the engine's scene aliases, and `environment.extends` and `pipeline.environment` look in environments. If a name exists in the expected namespace, it binds there even if another namespace has the same name. If it exists only in other namespaces, report the expected kind and the kinds present. If no declaration matches, report an unknown name and give candidates from the expected namespace when available. Never coerce a string, enum member or provider ID to a reference or fall back to a different kind.
3. `@engine.default` is a built-in environment reference. It is valid only in environment reference positions and cannot be declared or shadowed. Offline checking treats it as symbolic. The adapter supplies its recipe during planning or execution. Custom environments can extend an environment declared later, but inheritance must be acyclic. A local requirement that repeats an inherited kind and name must pin the same normalized version.
4. Reject a second engine, duplicate names in the same namespace, duplicate object fields, duplicate scene aliases, duplicate tool or SDK names of the same kind in one environment, and duplicate bound scenes in a selection. A scene and store both named `qa` are legal. Every element of a scene array must individually bind to a scene. An array cannot mix strings with references or silently discard duplicates.

## Content policies

See the [live content qualification matrix](content-qualification-acceptance.md) for staged inventory and publication evidence.

Declare a named `content_policy` at the top level and select it with `content_policy = @name` on a package step. Policy names are scoped to the definition. Forward references work, and the same policy can be used by several pipelines or several steps. The field resolves policy names contextually, so a scene or store may share the name. A package may also read a visible policy-valued binding, including a `parameter` of type `content_policy`.

```text
format 2
engine unreal {
    project = "HarborGame/HarborGame.uproject"
    scenes = { harbor = "/Game/Maps/Harbor" }
}

content_policy prototype {
    editor_content = report
    restricted_content = report
    unlisted_maps = report
    restricted_paths = ["/Game/Prototypes/", "/Game/Temporary/", "/Game/Developers/"]
    allowed_paths = ["/Game/Prototypes/Shared/"]
}

content_policy production {
    editor_content = block
    restricted_content = block
    unlisted_maps = block
    restricted_paths = ["/Game/Prototypes/", "/Game/Temporary/", "/Game/Developers/"]
}

pipeline qa {
    package { configuration = development scenes = [@harbor] strict = true content_policy = @prototype }
}
pipeline release_game {
    package { configuration = shipping scenes = [@harbor] strict = true content_policy = @production }
}
```

- `editor_content`, `restricted_content` and `unlisted_maps` accept the bare severities `ignore`, `report` and `block`. Each defaults to `ignore`. A declaration needs at least one `report` or `block` rule.
- `unlisted_maps` compares staged maps with the package step's explicit `scenes`. It includes maps brought in by dependencies or project cook settings. Unreal's built-in `/Engine/Maps/Entry` startup map is exempt.
- `restricted_content` at `report` or `block` requires nonempty `restricted_paths`. Omit `restricted_paths` when `restricted_content` is `ignore`. Each written path list must be nonempty.
- A path is a quoted absolute Unreal virtual path under a mount such as `/Game/` or `/PluginName/`. Segments use ASCII letters, digits and underscores, with single forward slashes as separators. A trailing slash selects a directory and its descendants. Without a trailing slash, the rule selects one exact long package name such as `/Game/Maps/Harbor`. Object names, file extensions, traversal, filesystem paths and wildcards are invalid. Comparisons use ASCII case folding, and plans display paths in lowercase.
- `allowed_paths` defaults to an empty list. Each exception must lie strictly inside a restricted directory. Exceptions apply only to `restricted_content`. Duplicate and overlapping rules within either list are rejected, including case-only duplicates. A directory rule matches at a slash boundary, so `/Game/Temp/` does not include `/Game/Tempest/`.

Package configuration and strict packaging are independent of the policy. Packages without a policy keep their existing behavior. Format 1 has no content-policy declarations or package field.

`check` validates the declaration and shows each package's selection or runtime input requirement. `plan` resolves the selection using the supplied inputs and checks the selected engine's capabilities. On qualified UE 5.9.0 Win64 Game packages with explicit scenes, the verifier evaluates every shipped package ID against all active rules. Any `block` finding fails the package. A `report` finding can explain the same unexpected ID for strict verification when no rule blocks that ID and the inventory is complete. Other inventory and build checks continue to apply. [Qualified packaging and publication examples](workflows.md#review-packaged-content)

## Diagnostics

A format 2 diagnostic must identify a one-based UTF-8 byte offset in the original file, counting a BOM when present. Point at the first byte of the offending value or reference, at the second declaration name, key or array entry for a duplicate, and at the closing delimiter for a missing required field. For a second engine, point at the second `engine` keyword. For an unknown field, point at its key. Point at the token where invalid syntax becomes detectable, or one byte past the input when the token is missing at EOF. An inheritance-cycle diagnostic points at a parent reference closing the reported cycle and includes the cycle path. Variable and module diagnostics identify the source file when a path is available. A variable cycle points to the reference that closes the cycle. An import cycle or missing file points to the import path in the importing file. Additional line and column information or a span is allowed.

Type errors must give the expected type and the received form. For a reference with the wrong kind, identify the name and the kind or kinds found. Suggested corrections must match the expected kind. Example wording below uses the Harbor declarations.

| Invalid edit | Diagnostic anchor and correction |
| --- | --- |
| `publish { to = "qa" }` | At the opening quote. Expected a store reference, got a string. Use `to = @qa`. |
| `package { configuration = "shipping" }` | At the opening quote. Expected a bare configuration member, got a string. Use `configuration = shipping`. |
| `publish { to = @harbor }` | At `@harbor`. Expected a store reference, but `harbor` is a scene. Use `to = @qa`. |
| `store qa { provider = "directory" path = "artifacts/qa" }` | At the opening quote of `"directory"`. Use the registered bare ID `provider = directory`. |

## Equivalent Harbor definitions

Both complete definitions use the same project, map bindings, exact target, environment and directory store. The build step requests Editor Development, and the package requests Game Development with the exact target `HarborGame`. The pipeline omits platform so the native host is selected. It selects `studio`, which extends the engine default with a Python pin. The pipeline preserves the scene order `night`, `harbor` and boots `harbor`. Publish consumes the immediately preceding strict package. The pipeline comes first to exercise forward binding for the environment, store and scene aliases. Running it requires a Harbor project with these maps and targets, a prepared environment and a qualified Win64 Launcher installation with legacy Pak.

### Format 1

```text
format 1

pipeline qa_drop {
    environment = "studio"
    build { role = "editor" }
    package {
        role = "game"
        configuration = "development"
        target = "HarborGame"
        scenes = ["night", "harbor"]
        boot = "harbor"
        strict = true
    }
    publish { to = "qa" }
}

environment studio {
    extends = "engine.default"
    tool python { version = "3.13.2" }
}

engine unreal {
    project = "HarborGame/HarborGame.uproject"
    scenes = {
        harbor = "/Game/Maps/Harbor"
        night = "/Game/Maps/Night"
    }
}

store qa { provider = "directory" path = "artifacts/qa" }
```

### Format 2

```text
format 2

pipeline qa_drop {
    environment = @studio
    build { role = editor }
    package {
        role = game
        configuration = development
        target = "HarborGame"
        scenes = [@night, @harbor]
        boot = @harbor
        strict = true
    }
    publish { to = @qa }
}

environment studio {
    extends = @engine.default
    tool python { version = "3.13.2" }
}

engine unreal {
    project = "HarborGame/HarborGame.uproject"
    scenes = {
        harbor = "/Game/Maps/Harbor"
        night = "/Game/Maps/Night"
    }
}

store qa { provider = directory path = "artifacts/qa" }
```

## Conformance cases

Use the complete Harbor files as the baseline. Apply each change independently. Format 2 outcomes specify offline parsing and binding, with engine and store execution outside the test.

| Edition and change | Expected result |
| --- | --- |
| Format 1 as shown | Accept on 0.3.0 and subsequent readers. Bind `studio`, ordered scenes `night` then `harbor`, boot `harbor` and store `qa`. Publish consumes step 2. |
| Format 2 as shown | Accept on a format 2 reader with the same bindings and requested build options. The 0.3.0 and 0.3.1 readers reject the header. |
| Format 2, change `environment = @studio` to `environment = @engine.default`, or omit it | Accept. Select the engine default in either variant. |
| Format 2, rename scene alias `harbor` and its scene references to `qa` | Accept. `@qa` resolves to the scene in `scenes` and `boot`, and to the store in `publish.to`. |
| Format 2, set the store path to `"artifacts/\${build}"` | Accept. The decoded path is the literal `artifacts/${build}`. |
| Format 2, apply any one invalid edit from [Diagnostics](#diagnostics) | Reject at the identified value with the expected field type or reference kind. |
| Format 2, use `scenes = [@night, "harbor"]` or `scenes = [@night, @qa]` | Reject at the second element. The first variant has a string and the second names a store. |
| Format 2, use `scenes = [@night, @harbor, @night]` | Reject at the second `@night`. |
| Format 2, use `scenes = []` or `scenes = [@night]` | Reject the empty list at `[` in the first variant and the boot reference outside the selection in the second. |
| Format 2, set `to = @missing` or `to = @engine.default` | Reject at the reference. The first name is unknown and the second belongs to the environment kind. |
| Format 2, add `store qa { provider = directory path = "artifacts/other" }` | Reject at the second store's name. |
| Format 2, set `extends = @studio` inside `studio` | Reject at `@studio` with the cycle `studio -> studio`. |
| Format 2, add a bare `package` between the strict package and `publish` | Reject publication at `@qa`. The nearest package is non-strict. |
| Format 2, set `strict = "true"` or `strict = 1` | Reject at the value. A boolean is required. |
| Format 2, set `target = HarborGame` or `version = 3` | Reject at the value. A quoted literal is required. |
| Format 2, set `target = $name` when `name` is undeclared | Reject at `$` with an unknown binding diagnostic. |
| Format 2, set the store path to `"artifacts/${name}"` | Resolve the scalar binding `name` and validate the resulting path. If it is undeclared, reject at `$`. |
| Format 1, apply `to = @qa` or `configuration = development` | Reject under the format 1 grammar, which requires quoted values in both fields. |
