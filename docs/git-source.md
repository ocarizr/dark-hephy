# Git project source evidence

Set `DARKHEPHY_GIT` to the absolute path of a trusted operator-installed Git binary outside the
checkout to enable cleanliness inspection. Dark Hephy identifies the project workspace from the
nearest Git metadata for the resolved project descriptor. The source engine retains its own
revision discovery and identity. An explicit directory or Perforce binding takes precedence
according to the existing source binding rules.

`doctor WORKFLOW --json` and `plan WORKFLOW --json` may include a `project_source` object with
`provider` set to `git`, `cleanliness` set to `clean`, `dirty`, or `unknown`, and `revision` set to the
Git object name when readable. Text doctor and plan report the same observation. For applicable
Unreal steps, the local `build-result.json` and selected `package-result.json` use the same optional
object. Existing receipts may omit it. Bare doctor retains its existing text interface.

The observation includes staged changes, modified or deleted tracked paths, untracked and
unignored paths, and relevant changes in initialized submodules. Git can resolve ignored paths
from checkout ignore files, the repository exclude file and supported operator exclude paths. Incomplete or unsupported repository
metadata or configuration, unavailable Git and ambiguous results yield `unknown`. Dark Hephy
can still read a detached HEAD and loose or packed refs, including linked-worktree metadata,
without invoking Git.

The probe uses a temporary metadata directory and a copy of the index. It reads Git objects
locally and disables index refresh writes, prompts, hooks, filesystem monitors and network
protocols. It cannot prove workspace cleanliness for paths that require an external filter.
An observation cannot prove Git LFS payload presence or integrity.

The observation is taken during planning, before the run creates its outputs. It is independent
of revision revalidation. All three states are informational. Verified manifests, immutable
publication keys and replay comparisons use their existing evidence.
