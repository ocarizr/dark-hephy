# Using one workflow on five build servers

The examples below are job definitions for a **game repository** containing `Build.dh`. They target the designed CLI. Put a pinned Dark Hephy bundle on each agent, provision the engine and target SDK, hydrate game sources and use a clean per-job checkout. Choose the same `--target` when comparing targets across hosts. For preflight, the host must be able to build and run its own editor. The shared invocation is:

```sh
darkhephy run preflight --out reports
```

The CLI writes `reports/run.json`, logs and, when tests ran, `reports/tests/junit.xml`. Run collectors even on failure. A failure before tests produces a failed job with diagnostics and potentially no JUnit file. Collecting reports must preserve the CLI exit status. A pre-existing, nonempty `reports` directory is rejected to prevent stale success from an earlier job. For a persistent agent allocate a unique per-job work directory or output path and point all collectors at that same path.

| Host and reference file | Installation in the game repository | Agent contract and results |
| --- | --- | --- |
| [Jenkinsfile](../examples/ci/jenkins/Jenkinsfile) | Save as `Jenkinsfile` and create a Pipeline from SCM or multibranch job. | Apply label `darkhephy-ue5-linux` to disposable Linux agents. Declarative checkout supplies the workspace. Install the JUnit publisher. The `always` block collects XML and archives the evidence. |
| [Horde BuildGraph](../examples/ci/horde/DarkHephy.xml) and [job template](../examples/ci/horde/template.json) | Put XML at `Build/Graph/DarkHephy.xml` under the synced root. Add the template object to the stream's `templates` array and expose it on a dashboard tab. | Map `DarkHephyWin` to the studio's Windows pool/workspace. Provision the bundle entry point at `Build/Tools/darkhephy.exe` under that root. The single node invokes the CLI and fails for a nonzero exit. |
| [TeamCity settings](../examples/ci/teamcity/settings.kts) | Place in `.teamcity/settings.kts`, enable Kotlin versioned settings from the game VCS root and use the DSL version supported by the server. | Define agent parameter `darkhephy.engine=ue5-linux`. The job checks out its settings root, imports JUnit through XML Report Processing and retains `reports/**`. |
| [CircleCI configuration](../examples/ci/circleci/config.yml) | Save as `.circleci/config.yml`. Replace `studio/ue5-linux` with a registered machine-runner resource class. | Self-hosted Linux machine runner with the UE installation available to its service account. The test and artifact collection steps use paths relative to the checkout. |
| [GitLab CI](../examples/ci/gitlab/gitlab-ci.yml) | Save as `.gitlab-ci.yml`. | Register a Linux runner tagged `darkhephy-ue5-linux`. The job uploads JUnit and the report directory even when the script fails. |

Horde owns the checkout, agent lease and graph lifecycle. The graph deliberately has one execution node so that the CLI retains the same step ordering locally. Horde streams the step log. The supplied minimal graph leaves report files in the workspace; a studio that needs retention must register its artifact type and collect `reports` in its agent finalization procedure, including on failure. A successful-node upload alone misses failed preflights. Use a fresh workspace or job-specific reports path when reusing a warm Perforce client. A shelf job must record the applied base and shelf before invoking the CLI. [Horde jobs and agent types](https://dev.epicgames.com/documentation/en-us/unreal-engine/horde-build-automation-for-unreal-engine) · [BuildGraph task reference](https://dev.epicgames.com/documentation/unreal-engine/buildgraph-script-tasks-reference-for-unreal-engine)

## Packaging and publication

To produce a package, change the invocation to `darkhephy run package --target linux --out reports` on a supported Linux worker. Retain `reports/products/` and `run.json`. To publish the validated Harbor package, select `qa_build` on a protected worker with write access to the configured `qa` store. Store publication is a workflow effect. CI report retention is independent and still runs when publication fails.

The sample jobs assume SCM access is already configured through the host and that the checkout contains real LFS assets. Provision LFS hydration before the CLI command if the host checkout leaves pointers. Keep secrets in CI-managed bindings. Scheduling, pull-request triggers, shelf triggers, retention duration and credential grants are studio settings. [Jenkins test and artifact steps](https://www.jenkins.io/doc/pipeline/tour/tests-and-artifacts/) · [TeamCity Kotlin DSL](https://www.jetbrains.com/help/teamcity/kotlin-dsl.html) · [CircleCI configuration reference](https://circleci.com/docs/reference/configuration-reference/) · [GitLab job artifacts](https://docs.gitlab.com/ci/jobs/job_artifacts/)
