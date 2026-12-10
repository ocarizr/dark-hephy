# VS Code development environment

This page describes the v1 editor design. The extension registers language ID `darkhephy` for `.dh`. Its purpose is to let a developer write, inspect and run the same definition CI will use. Installation supplies syntax coloring and offline feedback on a supported host. The extension has a small TypeScript client because that is the VS Code extension API boundary. The parser, binder, catalog and language server are the native C++ implementation shared with the CLI. [VS Code language server guide](https://code.visualstudio.com/api/language-extensions/language-server-extension-guide)

## Editing a pipeline

1. Open `Build.dh`. A TextMate grammar provides immediate coloring for declarations, identifiers, values and comments. Start the shipped, verified `darkhephy lsp` binary in the workspace extension host. Unsaved document text takes precedence over the file on disk.
2. Inside `pipeline`, completion offers portable steps and installed operations from the selected engine. Within `package { }` it offers unused fields, allowed enum values and declared logical scene names. Completion returns documentation and the smallest valid insertion.
3. Hovering over `strict` explains inventory verification, the explicit-scene requirement and required engine capability. Go to definition on `to = "qa"` selects the corresponding store. References and rename of a store or scene update only bound references in the same document. Conflicting names fail the edit.
4. A misspelled scene, missing output edge or unsupported capability produces the same diagnostic code as `darkhephy check` or `plan`, as appropriate. Offline diagnostics report what is statically known. Host-dependent findings are marked with the host profile that produced them. Quick fixes suggest existing field names or resources when unambiguous.
5. Document symbols outline the engine, stores and pipelines. Formatting preserves comments, quotes strings consistently and keeps step order. A file with incomplete syntax still gets partial symbols and diagnostics without reformatting away the error.

## Plan, run and inspect

CodeLens offers **Plan** and **Run** on each workflow. The command palette also lists built-in workflows for a minimal file. Plan reads the current buffer for static analysis; execution of an on-disk plan or run requires saving the definition, including any edits that changed it. Show the resolved target, engine build, steps, effect classes, output directory and unsupported capabilities. Publishing is visible as a named store write.

On Run, invoke the selected installed CLI using executable plus argument array, set the working directory to the definition directory and create a new output directory. Display progress by step, link diagnostics to source ranges or project assets, and open JUnit failures, `run.json` or a product folder from the results view. Stop requests CLI cancellation. Avoid inventing an editor-specific scheduler or translating a pipeline into VS Code shell tasks. A stale result remains associated with its recorded document hash and run ID after edits.

## Trust, remotes and distribution

In Restricted Mode, allow declarative syntax, formatting and static diagnostics using the extension's bundled, trusted binary and catalog. Disable execution, host probing, workspace-supplied executable paths and custom executable plugins. Declare limited Workspace Trust support. After trust is granted, resolve the configured bundle and check the server protocol and catalog version before enabling runnable features. For SSH, WSL and dev containers, run the server and engine probes on the workspace host. Explain unsupported OS/architecture in the editor and keep syntax features available. [VS Code Workspace Trust](https://code.visualstudio.com/api/extension-guides/workspace-trust)

Publish platform-specific VSIX packages for the certified CLI architectures. Bundle a matching server and catalog; an explicitly selected installed CLI must handshake on protocol major and catalog edition. Show a single actionable mismatch with the detected versions. Core editor features work offline. Language-server stdout carries LSP messages only. Use incremental document synchronization, cancellation and debounced diagnostics. Version diagnostics by document revision to discard late results.

## Acceptance

Run the same valid and invalid fixture corpus through the CLI and LSP. Verify equivalent field ranges for UTF-8 source with non-ASCII text, CRLF and unsaved edits. Exercise completion after a half-typed field, navigation to a later store, rename with collision, formatting idempotence, remote-host CLI selection and cancellation of an active smoke run. In an untrusted workspace containing a provider executable, opening a file must never start that executable. On the reference machine a 1,000-line definition should publish static diagnostics within 200 ms p95 after the debounce interval on a warm server.
