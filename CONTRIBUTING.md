# Contributing

## From task to pull request

Use one chat, one branch and one pull request per task. Fetch the latest `origin/main` and start the branch there. An isolated worktree lets another task keep its own pending edits. Name the branch `<task_type>/<domain>/<work_name>`, for example `feature/release/publish_main_commits`.

Start behavior changes with a failing test. Follow the [native development guide](docs/native-development.md) for the native C++ MSTest suites, the Release build and the current pytest suite under `python/`.

Every PR into `main`, including documentation-only changes, must set `DARKHEPHY_VERSION` in `src/version.hpp` to a unique numeric `X.Y.Z` greater than the version on the latest main. Each component is an ASCII decimal integer with no leading zeroes except zero itself. The version check also recognizes the historical development baseline `0.1.0-dev`, whose only permitted successor is `0.1.0`. When another PR lands first, update your branch from main, check the version again and rerun the required checks.

Integrate changes into main only through a squash-merged PR. Each merged task produces one commit and one release.

## Release delivery and recovery

A push of one squash commit to main runs the version check, three host builds, native and CLI tests, and quality checks against that commit. After they pass, Actions tags the SHA as `vX.Y.Z` and publishes a GitHub Release containing the Windows x64 ZIP, Linux and macOS tarballs, and `SHA256SUMS`. Each archive includes the license and credits from that commit. To verify the downloaded archives, place them alongside the checksum file and run `sha256sum -c SHA256SUMS`.

If publishing is interrupted, use **Re-run failed jobs** on the original main workflow run. This reuses its tested binaries. The publisher resumes a matching draft by uploading missing files and verifies each digest before publishing. A completed release with matching contents succeeds on retry. A different tag target, conflicting asset, or incomplete public release fails the job. Inspect the SHA and assets on a collision before taking any corrective action.

## GitHub settings for maintainers

Before integrating the release workflow, enable **Allow squash merging** as the sole merge method. Protect `main` with an active branch rule that requires a pull request, blocks force pushes and deletion, and applies to administrators without bypass. Preserve existing required checks, review requirements and other protections when editing a rule.

Require the **Release version**, **quality**, and all three **native** matrix checks from GitHub Actions. Select **Require branches to be up to date before merging** so two PRs checked against the same base cannot both land with the same version. Select the check names from this PR's run. Allow the publish job's `GITHUB_TOKEN` to write repository contents and create release tags. If applying tag rules to `v*`, allow the workflow to create tags and block subsequent tag updates and deletion.
