# CI reference jobs

The Jenkins, Horde, TeamCity and CircleCI validation examples run `studio_validate` from the [example build definition](../examples/ci/Build.dh) on Windows x64. Copy the format 2 definition to the game checkout as `Build.dh` and update the project path and SDK pin. All four wrappers use the same CLI command and expose a typed environment recipe choice. The job validates assets using a qualified installed Unreal editor and a custom SDK already prepared by the worker operator.

Install Dark Hephy 0.6.0 on the agent and put the CLI on PATH, or use the explicit bundle path in the Horde example. Configure `DARKHEPHY_ENGINE_ROOT` and `DARKHEPHY_DEPENDENCY_ROOT` in the agent service environment. Populate `sdk/id-studio_sdk/version.txt` with `2.4` and put the SDK headers under `sdk/id-studio_sdk/include/`. Use a fresh game checkout and a new run output path for each execution. Keep the dependency root and operator policy outside game-controlled paths.

Verify the agent under its service account before enabling the job.

~~~powershell
darkhephy doctor studio_validate
darkhephy plan studio_validate --json
darkhephy run studio_validate --out reports/run
~~~

Use `studio_setup` in place of `studio_validate` if this agent should prepare a missing SDK during the job. Point `DARKHEPHY_PROFILE` at an operator-owned profile with an [exact-version preparation grant](providers.md#environment-preparation-grants) for `studio_sdk`. For a staged grant, populate the same SDK layout under the grant's `sourceRoot`. Preview `studio_setup` first and confirm the proposed action and destination. Subsequent runs reuse the inspected SDK. The worker operator still supplies Unreal and its prerequisites. A staged grant for this job uses the following profile.

~~~json
{
  "schema": 1,
  "prepare": {
    "sdk": {
      "studio_sdk": { "version": "2.4", "sourceRoot": "D:/WorkerStaging" }
    }
  }
}
~~~

| Host and file | Installation and result retention |
| --- | --- |
| [Jenkinsfile](../examples/ci/jenkins/Jenkinsfile) | Save as `Jenkinsfile` and create a Pipeline from SCM or multibranch job. Assign the `darkhephy-ue5-win64` label and enable the PowerShell Pipeline step. Use a disposable workspace. The `always` block archives reports after success or failure. |
| [Horde BuildGraph](../examples/ci/horde/DarkHephy.xml) and [job template](../examples/ci/horde/template.json) | Put the XML at `Build/Graph/DarkHephy.xml` under the synced root and the executable at `Build/Tools/darkhephy.exe`. Add the template to the stream and map `DarkHephyWin` to a Windows pool. Horde streams the execution log. Collect `reports` in the agent finalizer for retention after success or failure. |
| [TeamCity settings](../examples/ci/teamcity/settings.kts) | Put the file in `.teamcity/settings.kts` and enable Kotlin versioned settings with the installed server's DSL version. Set the Windows agent parameter `darkhephy.engine=ue5-win64`. The command-line step runs in the clean checkout and TeamCity collects `reports/**`. The DSL enables artifact publication for failed builds. |
| [CircleCI configuration](../examples/ci/circleci/config.yml) | Save as `.circleci/config.yml` and replace `studio/ue5-win64` with a self-hosted Windows machine-runner resource class. The PowerShell step returns the CLI exit code and the artifact step collects `reports`. |

Retain the console output and `reports/run/environment.json` when present. A rejection before the CLI claims the output directory appears only in console output. The current smoke-test workflow retains native Unreal JSON and its log in the step directory. The [GitLab design example](../examples/ci/gitlab/gitlab-ci.yml) still targets the planned v1 report contract.

The shared Windows CLI invocation is exercised by the [environment qualification](environment-qualification.md). Agent registration, plugin versions, credential bindings, scheduling and artifact retention need validation on each CI service. Hydrate LFS assets before invoking Dark Hephy. Use the [secret store worker](secret-stores.md) for a workflow that consumes a cloud secret. [Jenkins Pipeline steps](https://www.jenkins.io/doc/pipeline/steps/workflow-durable-task-step/) · [BuildGraph tasks](https://dev.epicgames.com/documentation/unreal-engine/buildgraph-script-tasks-reference-for-unreal-engine) · [TeamCity Kotlin DSL](https://www.jetbrains.com/help/teamcity/kotlin-dsl.html) · [CircleCI configuration](https://circleci.com/docs/reference/configuration-reference/)

## Source build on a disposable Windows worker

The [UE 5.9.0 source definition](../examples/ci/ue59-source/Build.dh) selects `engine.default` for HarborGame Editor and ordinary Win64 Client and Server workflows. Use Dark Hephy 0.6.0 on a disposable Windows x64 worker with the pinned source checkout, the [approved Microsoft layout](unreal-source-prerequisites.md#prepare-the-microsoft-offline-layout) and access to Epic's dependencies. Stage the [phase script](../examples/ci/ue59-source/Invoke-Ue59Phase.ps1) and the definition in an operator-controlled directory. Materialize HarborGame next to the definition with the fixture helper and its `--engine` option. This enables the map dependencies available in the selected checkout. Grant the standard worker write access to the HarborGame subdirectory, the engine checkout and a separate results directory. Stage the executable and operator profile outside the project with standard-worker read access.

For cold Editor and package jobs, generate a profile covering both the approved Build Tools layout and the [pinned Developer Pack and operator grant](unreal-source-prerequisites.md#stage-the-pinned-net-framework-sdk-installer). An already prepared worker can reuse its compatible registered SDK. Run doctor under the standard account and record the selected SDK separately from Unreal's bundled .NET SDK.

Have the controller render the same job parameters in both PowerShell 7.3+ sessions. Use absolute paths and bind the job to the same worker instance across the handoff.

~~~powershell
$job = @{
    DarkHephy = 'C:/WorkerTools/DarkHephy/darkhephy.exe'
    Definition = 'C:/WorkerInputs/Harbor/Build.dh'
    Engine = 'C:/WorkerEngines/UE-5.9.0'
    Profile = 'C:/WorkerConfig/ue59.json'
    Pipeline = 'build_editor'
    Configuration = 'development'
}
$phaseScript = 'C:/WorkerInputs/Harbor/Invoke-Ue59Phase.ps1'
~~~

Run the phase script under the identity assigned to each stage. Capture stdout, stderr and the exit code for each invocation.

~~~powershell
# Elevated administrator on the selected worker.
& $phaseScript @job -Phase Machine
exit $LASTEXITCODE
~~~

~~~powershell
# Standard worker, scheduled after the administrator phase exits 0.
& $phaseScript @job -Phase Worker -OutputDirectory 'C:/WorkerResults/job-101-editor'
exit $LASTEXITCODE
~~~

The standard worker can also use `-Phase Doctor` or `-Phase Plan` with the same arguments to collect read-only JSON. On exit 4, drain the worker, restart Windows through the controller, and rerun the administrator stage with the same job parameters. Schedule the standard stage only after exit 0. On exit 3, use the reported outcome to diagnose the block. If the VC++ runtime is absent from the base image, package preflight can remain blocked until the runtime is present and independently observed. The Microsoft profile generator supplies MSVC and Windows SDK grants and can add the separate `netfx_sdk` grant.

Generate the HarborGame maps with the [fixture map generator](unreal-fixture-reproduction.md#win64-launcher-execution) and the built Editor, then schedule `package_client` and `package_server` with fresh result paths. For a worker already provisioned externally, select `package_client_external` and use the standard stage directly. Retain plan and doctor JSON, phase exit statuses, setup records, UBT selection, target receipts, and stage/archive hashes per run. [Source operator guide](unreal-source-prerequisites.md) · [Cold-worker acceptance procedure](provisioning-acceptance.md#milestone-6-phase-a)

## Trigger inputs

The `recipe` parameter accepts `@studio` for the pinned SDK or `@engine.default` for the engine environment. Select a value in the trigger form or use the API parameters for your CI installation. The definition defaults to `@studio`. Apply the same trigger values to workflow `doctor`, `plan` and `run`.

| CI | Trigger mapping |
| --- | --- |
| Jenkins | Declarative choice `DARKHEPHY_INPUT_STUDIO_RECIPE` is exported to the agent environment. A static PowerShell script builds one `recipe=VALUE` argument and passes it after `--input`. |
| Horde | The template list emits fixed `-Set:Recipe=studio` or `-Set:Recipe=engine` arguments. BuildGraph constrains the option and maps it to a fixed resource reference in the Spawn argv. |
| TeamCity | The select build parameter `env.DARKHEPHY_INPUT_STUDIO_RECIPE` is placed in the process environment. The job script stays static. |
| CircleCI | The pipeline enum `recipe` sets the job's `DARKHEPHY_INPUT_STUDIO_RECIPE` variable, for example `{"parameters":{"recipe":"@engine.default"}}` in an API trigger. |

Pass each `NAME=VALUE` as a single argument. In a POSIX shell use `--input "label=$LABEL"`. In PowerShell 7.3 or later, use native argument passing with `--input ('label=' + $env:LABEL)`. Prefer an explicitly declared environment binding when a runner's shell has legacy native quoting. Keep the command, executable, workflow name and switch names fixed in the wrapper. Avoid inserting trigger text into Groovy, PowerShell, BuildGraph or other command source. Jenkins uses a literal PowerShell body, Horde maps only fixed choices, and TeamCity and CircleCI pass their values as environment data. [Jenkins parameter and quoting rules](https://www.jenkins.io/doc/book/pipeline/jenkinsfile/#string-interpolation) · [Horde job parameters](https://dev.epicgames.com/documentation/unreal-engine/horde-build-automation-for-unreal-engine) · [BuildGraph options](https://dev.epicgames.com/documentation/unreal-engine/how-to-use-buildgraph-for-unreal-engine) · [TeamCity build parameters](https://www.jetbrains.com/help/teamcity/configuring-build-parameters.html) · [CircleCI pipeline parameters](https://circleci.com/docs/guides/orchestrate/pipeline-variables/)

Local tests exercise the CLI argument and environment contracts for all four wrapper configurations. The tests require no scheduled jobs, enrolled agents or CI service calls.

## Packaging and publication

Use `darkhephy run package --out reports/run` for a project-default Development build. To publish a verified Harbor QA drop, select `qa_drop` on a qualified Win64 worker and configure the store and grants in the [QA workflow guide](workflows.md#publish-a-verified-qa-package). Retain the package inventory and console output, which identifies the receipt on successful publication. CI report retention is independent of store publication.

The same build definition has optional `studio_build` and `studio_ship` workflows for a native game. The existing reference jobs select `studio_validate`. On a prepared worker, preview and run the chosen build job with a fresh output path.

~~~powershell
darkhephy doctor studio_build --json
darkhephy plan studio_build --json
darkhephy run studio_build --out reports/build
darkhephy doctor studio_ship --json
darkhephy plan studio_ship --json
darkhephy run studio_ship --out reports/shipping
~~~

Retain `environment.json` and each `build-result.json` with its UBT evidence for compilation. For ordinary Shipping retain `package-result.json`, the UAT log and the archive. This package uses the game's packaging settings. Select a strict QA pipeline separately when the worker and project meet the [strict packaging requirements](build-qualification.md). Shipping boot verification is unavailable.

## Typed Harbor QA

Use the shared [definition, module and PowerShell worker](../examples/ci/typed-qa/) for verified QA ZIPs on all four adapters. Install Dark Hephy 0.6.0 on a standard Windows x64 worker with the qualified UE 5.9.0 tools. Copy `typed-qa/` into the checkout root and materialize the project at `typed-qa/p/HarborGame.uproject` with its declared map. The root `Build.dh` remains the asset-validation entry point and assumes the separate project path declared in that file.

Set `DARKHEPHY_ENGINE_ROOT` and `DARKHEPHY_PROFILE` in the service environment. Provision an operator-owned schema 1 profile outside the checkout. Create the destination root before the first job. Give the QA worker write access to its disposable workspace and grant publication only under the absolute `typed-qa/qa` subtree. For example:

~~~json
{
  "schema": 1,
  "effects": ["read", "write_scratch", "publish"],
  "stores": { "qa": { "allowedRoot": "C:/Worker/Checkout/typed-qa/qa" } }
}
~~~

Select an imported Development default or override the flavor with `development` or `shipping`. Use a lowercase branch slug and a positive decimal CI build number. All four wrappers run strict Win64 Game Pak verification with the prototype warning policy, export a named ZIP, and publish it under `typed-qa/qa/<branch>/<build_number>`. Shipping selects a build configuration. Choose the separately scoped production gate explicitly when a release must block on policy findings.

| Entry | Harbor QA trigger and retention |
| --- | --- |
| Jenkins | Enable `HARBOR_QA` and set the flavor, branch and build number parameters. Archive the top-level QA reports in the always block. |
| Horde | Install the [QA job template](../examples/ci/horde/harbor-qa-template.json) and [BuildGraph](../examples/ci/horde/HarborQa.xml). Put the CLI in `Build/Tools` and select the public job parameters. Use the operator-set `QaWorkspace` when the graph engine is outside the synced root. Use a different AutomationTool installation for the outer BuildGraph so nested UAT can acquire its mutex. Configure the agent finalizer to retain the QA console log and the top-level QA report files even when Spawn fails. |
| TeamCity | Run `DarkHephy_HarborQa` on the prepared Windows agent. Set its flavor, branch and build number. Retain the top-level QA reports and build log after failures as well as successful runs. |
| CircleCI | Use a self-hosted Windows resource class and set `harbor_qa` to true. For example, pass `{"harbor_qa":true,"qa_flavor":"shipping","qa_branch":"release","qa_build_number":"42"}` as pipeline parameters. The always step stages compact files for artifact storage. |

Run the common worker locally in a fresh checkout.

~~~powershell
powershell.exe -NoProfile -NonInteractive -File ./typed-qa/Invoke-HarborQa.ps1 -Flavor default -Branch local -BuildNumber 1
~~~

The script calls doctor, plan and run with the same definition and input values. It propagates the first failing status. Rejections before the run claims its output path may have only console text and preview evidence. For a blocked content gate, retain the content report and inventory when present. A completed run prints its store receipt. Preserve that receipt with the published manifest and ZIP in the artifact store.

Run a release policy on its own authorized worker. Supply a separate definition or profile/store root for production instead of sharing the QA store or granting production access to general QA jobs.

~~~powershell
$env:DARKHEPHY_INPUT_QA_BRANCH = 'release'
darkhephy plan harbor_qa --file typed-qa/Build.dh --input flavor=shipping --input build_number=42 --input policy=@production --json
darkhephy run harbor_qa --file typed-qa/Build.dh --input flavor=shipping --input build_number=42 --input policy=@production --out reports/production
~~~

The wrappers retain JSON, text logs and invocation records from the top level of `reports/typed-qa`. Keep the staged build and export out of CI report uploads. Set report retention in the CI service and manage immutable drop retention at the store. For a verified drop, compare the archive and receipt before expiring any job-local copy. Use a new run directory after a failure. Retry publication with the same verified inputs and inspect the returned receipt before promoting downstream. See [shared-folder publication](providers.md#shared-folder-archive-publication) and [HTTP publication](providers.md#http-artifact-publication) for provider-specific retry rules.

## Separate source and artist delivery jobs

Run the [source worker phases](#source-build-on-a-disposable-windows-worker) as a controller-bound job on a dedicated worker. Retain the evidence from both identities and follow the restart handoff before scheduling any standard build. General validation and QA agents need no machine installer grants.

Stage [Perforce qualification definitions](../examples/ci/p4-qualification/) in their own producer workspace. Have the producer verify project and Engine identity, then run the [Editor bundle build and verification](ugs-editor-bundles.md). Keep producer work and its receipt available for a separately approved [publish-only continuation](ugs-perforce-publication.md). Bind the publisher to the exact Editor archive path and the operator-controlled source attestation. For application updates use a separate build and preview job, then approve the same verified bytes for live promotion. Capture the returned revision, independent reader readback, and installer version. Keep Engine and project source, tickets, environment values, and licensed payloads out of CI log artifacts.

These definitions can be scheduled from the same CI systems using separate workers and fixed workflow invocations. The [acceptance matrix](milestone-6-acceptance.md) records the live and local scope.
