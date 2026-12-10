# CI reference jobs

These five sample jobs target the v1 design and require adaptation for the current CLI. Put a pinned Dark Hephy bundle on each game agent, provision Unreal and its compiler and SDK, hydrate the game sources and allocate a clean per-job checkout. Set `DARKHEPHY_ENGINE_ROOT` to the installed engine.

The current CLI accepts the shared preflight invocation with a fresh output path.

```sh
darkhephy run preflight --out reports
```

Collect console output and the run step directories on success and failure while preserving the CLI exit status. The current smoke step retains the Unreal log and native JSON. The v1 samples expect JUnit and the designed run report layout. Remove or adapt their JUnit collectors and any report-path assumptions for current runs. Test the adapted configuration and retention on the CI service that will run it.

| Host and reference file | Installation in the game repository | Agent contract and results |
| --- | --- | --- |
| [Jenkinsfile](../examples/ci/jenkins/Jenkinsfile) | Save as `Jenkinsfile` and create a Pipeline from SCM or multibranch job. | Apply label `darkhephy-ue5-linux` to disposable Linux agents. Declarative checkout supplies the workspace. Install the JUnit publisher. The `always` block collects XML and archives the evidence. |
| [Horde BuildGraph](../examples/ci/horde/DarkHephy.xml) and [job template](../examples/ci/horde/template.json) | Put XML at `Build/Graph/DarkHephy.xml` under the synced root. Add the template object to the stream's `templates` array and expose it on a dashboard tab. | Map `DarkHephyWin` to the studio's Windows pool/workspace. Provision the bundle entry point at `Build/Tools/darkhephy.exe` under that root. The single node invokes the CLI and fails for a nonzero exit. |
| [TeamCity settings](../examples/ci/teamcity/settings.kts) | Place in `.teamcity/settings.kts`, enable Kotlin versioned settings from the game VCS root and use the DSL version supported by the server. | Define agent parameter `darkhephy.engine=ue5-linux`. The job checks out its settings root, imports JUnit through XML Report Processing and retains `reports/**`. |
| [CircleCI configuration](../examples/ci/circleci/config.yml) | Save as `.circleci/config.yml`. Replace `studio/ue5-linux` with a registered machine-runner resource class. | Self-hosted Linux machine runner with the UE installation available to its service account. The test and artifact collection steps use paths relative to the checkout. |
| [GitLab CI](../examples/ci/gitlab/gitlab-ci.yml) | Save as `.gitlab-ci.yml`. | Register a Linux runner tagged `darkhephy-ue5-linux`. The job uploads JUnit and the report directory even when the script fails. |

Horde owns the checkout, agent lease and graph lifecycle. The graph deliberately has one execution node so that the CLI retains the same step ordering locally. Horde streams the step log. The supplied minimal graph leaves report files in the workspace; a studio that needs retention must register its artifact type and collect `reports` in its agent finalization procedure, including on failure. A successful-node upload alone misses failed preflights. Use a fresh workspace or job-specific reports path when reusing a warm Perforce client. A shelf job must record the applied base and shelf before invoking the CLI. [Horde jobs and agent types](https://dev.epicgames.com/documentation/en-us/unreal-engine/horde-build-automation-for-unreal-engine) · [BuildGraph task reference](https://dev.epicgames.com/documentation/unreal-engine/buildgraph-script-tasks-reference-for-unreal-engine)

## Packaging and publication

For a local Development build, use `darkhephy run package --out reports` and retain the package step output. For a verified Harbor QA drop, select `qa_drop` on a qualified Win64 worker with the store and grants described in the [QA workflow](workflows.md#publish-a-verified-qa-package). Retain the package inventory and console output, which identifies the receipt on successful publication. CI report retention is independent of store publication.

The sample jobs assume SCM access is already configured through the host and that the checkout contains real LFS assets. Provision LFS hydration before the CLI command if the host checkout leaves pointers. Keep secrets in CI-managed bindings. Scheduling, pull-request triggers, shelf triggers, retention duration and credential grants are studio settings. [Jenkins test and artifact steps](https://www.jenkins.io/doc/pipeline/tour/tests-and-artifacts/) · [TeamCity Kotlin DSL](https://www.jetbrains.com/help/teamcity/kotlin-dsl.html) · [CircleCI configuration reference](https://circleci.com/docs/reference/configuration-reference/) · [GitLab job artifacts](https://docs.gitlab.com/ci/jobs/job_artifacts/)
