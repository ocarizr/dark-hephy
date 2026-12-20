# Contributing

## From task to pull request

Use one chat, one branch and one pull request per task. Fetch the latest `origin/main` and start the branch there. An isolated worktree lets another task keep its own pending edits. Name the branch `<task_type>/<domain>/<work_name>`, for example `feature/release/publish_main_commits`.

Start behavior changes with a failing test. Follow the [native development guide](docs/native-development.md) for the native C++ MSTest suites, the Release build and the current pytest suite under `python/`.

Changes to product code, native build inputs, runtime helpers, or release metadata require a new version. Documentation, examples, tests, fixtures, and the development and CI paths exempted in [the release policy](python/release/release_version.py) can use the current version. Paths outside those exemptions require a release. The required **Release version** check runs for every PR. A PR that elects to bump the version must meet the same version and changelog requirements as a required bump.

Set `DARKHEPHY_VERSION` in `src/models/public/darkhephy/models/version.hpp` to a unique numeric `X.Y.Z` greater than the version on the latest main. Each component is an ASCII decimal integer with no leading zeroes except zero itself. The historical development baseline `0.1.0-dev` has one permitted release successor, `0.1.0`. When another PR lands first, update your branch from main and rerun the required checks.

Before 1.0, intermediate PRs, fixes and documentation changes increment patch. A qualified, documented user-facing milestone increments minor once and resets patch to zero. If a milestone has material qualification gaps, use a patch increment and record the blockers. Reserve `1.0.0` for an explicit decision that the project is ready to make its stability commitments.

Integrate changes into main only through a squash-merged PR. Each merged task produces one commit. Commits that introduce a validated version publish a release.

## Milestone 7 engineering work

Review the [engineering constitution](docs/engineering-constitution.md) and [domain ownership matrix](docs/architecture-ownership.md) before extracting or moving code. Use the [ordered roadmap and acceptance scorecard](docs/milestone-7-engineering.md) to identify the task owner and evidence required in the PR.

## Writing release notes

Add a new section to the root [changelog](CHANGELOG.md) for every version bump. Use `## X.Y.Z` with the exact version from `src/models/public/darkhephy/models/version.hpp`. Keep earlier sections and put the newest version first. Use **Added**, **Changed**, **Fixed**, **Deprecated**, **Removed** and **Security** as level-three headings where applicable. Describe the effect for users or contributors. Label breaking changes and explain the migration steps.

For a milestone, use its version section to summarize the complete user-facing change and supported scope, including material limitations. The published notes for that milestone use this section alone. Preserve the intermediate entries.

After fetching main and committing your changes, run `python python/release/release_version.py origin/main HEAD`. It prints the new version for a release and prints nothing when the changes can keep the existing version. For a release, also run `python python/release/changelog.py check --base origin/main` and `python python/release/changelog.py notes HEAD vX.Y.Z` with the new tag name. The reviewer must compare the entry with the PR diff and verify its accuracy, including breaking changes and migration steps.

## Release delivery and recovery

A push of one squash commit to main runs the version check, three host builds, native and CLI tests, and quality checks against that commit. When they pass for a commit that introduces a new version, Actions tags the SHA as `vX.Y.Z` and publishes a GitHub Release containing the Windows x64 ZIP, Linux and macOS tarballs, and `SHA256SUMS`. Each archive includes the license and credits from that commit. To verify the downloaded archives, place them alongside the checksum file and run `sha256sum -c SHA256SUMS`.

Release notes are read from the changelog at the tested SHA. Minor and patch releases publish their own section. Major releases such as `2.0.0` include every recorded section after the preceding published major through the current version, newest first, with version headings intact. The first published major includes all recorded version sections through that release.

If publishing is interrupted, use **Re-run failed jobs** on the original main workflow run. This reuses its tested binaries. The publisher resumes a matching draft by uploading missing files and verifies each digest before publishing. A completed release with matching contents succeeds on retry. A different tag target, conflicting asset, or incomplete public release fails the job. Inspect the SHA and assets on a collision before taking any corrective action.

## GitHub settings for maintainers

Before integrating the release workflow, enable **Allow squash merging** as the sole merge method. Protect `main` with an active branch rule that requires a pull request, blocks force pushes and deletion, and applies to administrators without bypass. Preserve existing required checks, review requirements and other protections when editing a rule.

Require the **Release version**, **quality**, and all three **native** matrix checks from GitHub Actions. Select **Require branches to be up to date before merging** so two PRs checked against the same base cannot both land with the same version. Select the check names from this PR's run. Allow the publish job's `GITHUB_TOKEN` to write repository contents and create release tags. If applying tag rules to `v*`, allow the workflow to create tags and block subsequent tag updates and deletion.
