# Dark Hephy design v1.0

**Baseline · 7 December 2026.** This specification defines the first product release. The [current MVP](../README.md) implements local Unreal preflight and packaging, qualified Win64 selected-scene verification, and directory-store publication. See the [current workflow guide](workflows.md) for commands and requirements. In these documents, “ships” and “must” describe release requirements. Passing the [release gates](acceptance.md) is what qualifies an implementation as v1.0.

A team with an existing Unreal project writes one file and chooses a workflow. On a provisioned machine this is the entire description needed for a development package.

```dh
format 2
engine unreal { project = "Harbor/Harbor.uproject" }
```

```sh
darkhephy run package
```

The engine resource supplies the project, resolves the installed editor and implements operations such as `package`. A pipeline uses those operations by name. The same file travels from a workstation to an agent. CI chooses a machine, checks out a revision and retains results.

| If you are… | Start here | Decision it covers |
| --- | --- | --- |
| Onboarding a game | [Workflows](workflows.md) | Current first package, preflight, tests and QA publication |
| Writing a build definition | [Format 2 language](language-format-2.md) | Current syntax, migration, resources and defaults |
| Building the CLI or scheduler | [Runtime](runtime.md) | Resolution, plan identity, execution, cancellation and result formats |
| Implementing an engine | [Engine contract](engines.md) | Portable guarantees, capability negotiation and the UE5 adapter |
| Connecting studio infrastructure | [Providers](providers.md) | Source control, storage, symbols, DDC, build acceleration and SDK |
| Configuring a build server | [CI integrations](ci.md) | Jenkins, Horde, TeamCity, CircleCI and GitLab examples |
| Implementing the editor experience | [VS Code](editor.md) | Language server, diagnostics, commands and distribution |
| Checking environment support | [Build environment qualification](environment-qualification.md) | Exact Unreal identities, observed dependencies and exercised runtime paths |
| Reviewing build and package support | [Build targets and configurations qualification](build-qualification.md) | Exact engine, role, configuration and observed outcome |
| Building Dark Hephy itself | [Native development](native-development.md) | Visual Studio, MSBuild and native release artifacts |
| Reviewing Milestone 6 qualification | [Milestone 6 acceptance](milestone-6-acceptance.md) | Versions, evidence, limits and the 0.6.0 verdict |
| Refactoring for 0.7.0 | [Milestone 7 engineering roadmap](milestone-7-engineering.md) | Constitution, domain ownership, ordered tasks and acceptance gates |
| Reviewing scope or accepting a release | [Delivery and acceptance](acceptance.md) | Milestones, scenario coverage, usability and regression gates |

## Product boundary

The customer is a game team that already has a working engine project. A developer wants a quick answer before submitting changes. A build engineer wants the same checks on an agent, and QA wants a package traceable to the inputs tested. Dark Hephy owns the workflow, invokes the tools and explains the result. CI owns triggers, credentials and machine allocation. The engine owns serialization, dependency discovery, cooking and target SDK integration. The studio owns content, licenses, test definitions and release approval.

The first vertical slice is a local Unreal preflight and desktop package. The release adds the workflows and integrations marked **v1** throughout this design. Every unqualified support claim requires a passing fixture on a named platform. Future engine order is Unity, Godot, then CryEngine. The original proposal’s GitLab integration, Perforce, DDC, symbol and build-farm extension points remain in scope as specified in [Providers](providers.md).

## Architecture at a glance

```mermaid
flowchart LR
    F["Build.dh"] --> L["C++ language library"]
    L --> P["Planner"]
    L --> E["VS Code language server"]
    C["CLI on a workstation or CI agent"] --> P
    R["Engine resource and provider descriptors"] --> P
    P --> X["Executor"]
    X --> U["UE5 adapter"]
    X --> S["Source, artifact and studio providers"]
    U --> T["UBT, UAT, editor and commandlets"]
    X --> O["Reports, manifests and products"]
```

The current environment path resolves the workflow's capability-scoped Unreal recipe and any selected custom inheritance. Inspection feeds the planner's readiness report. During a run, an explicit `setup` permits the Provisioning library to materialize authorized custom dependencies. The runtime verifies the resulting environment before launching the adapter and passes the paths of selected custom dependencies to its children. Operator profiles supply preparation grants independently of the game definition. [Runtime](runtime.md#current-environment-execution) · [Providers](providers.md#environment-preparation-grants)

Product name in prose is **Dark Hephy**. Executable, package identifier and language identifier are `darkhephy`. The name derives from Hephaestus, the smith of Greek mythology. CLI verbs describe the work in the vocabulary game teams already use.
