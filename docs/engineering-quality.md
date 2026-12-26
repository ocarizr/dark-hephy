# Engineering quality checks

ENG-02 implements the [engineering constitution](engineering-constitution.md) and
[ownership matrix](architecture-ownership.md). The existing **quality** job runs the gate in
PR health and in the reusable workflow called by a main push. It uses the base already validated
by **Release version**. For a PR that is the current main parent of the tested merge commit.
For a main push it is the recorded previous main commit of the squash. QA-03 reaches zero
migration debt and activates the zero-debt check in PR and main health. Release candidates
also use it before publication.

## Reproduce locally

From the checkout root with Git, Python 3.12 and PowerShell 7 on PATH:

```sh
python -m pip install --upgrade -r python/testing/requirements.txt
python -m pytest --version
git fetch origin main
python -m pytest python/tests/engineering_checks/test_engineering_quality.py python/tests/engineering_checks/test_source_layout.py
python -m python.engineering.check_engineering --base origin/main
python -m python.formatting.check_format
```

Add `--revision HEAD` to measure the committed candidate as CI does. Add `--release` to require
zero ceiling, architecture and duplication findings and an empty exceptions register. A successful run prints all preferred-limit
advisories with file, line, callable, value and threshold. The bottom line summarizes the findings.
CI outputs these diagnostics in the job log.

## Counting and coverage

| Metric | Preferred | Ceiling |
| --- | ---: | ---: |
| Physical lines per file | 300 | 600 |
| Physical lines per callable | 40 | 100 |
| Cyclomatic complexity | 10 | 15 |
| Maximum control nesting | 3 | 4 |

Values strictly above a limit cross it. Physical lines include blanks and comments, with no extra
line for the terminating newline. A callable spans its first through last line inclusive. Count
each callable independently, including methods, local functions and lambdas. Nested callable
bodies affect their parent's physical span but own their own decisions and nesting. Complexity
starts at one. A bare scope, newline, comment or literal contributes no control decision.

| Source | Syntax and rules |
| --- | --- |
| Python | Python AST. Include decorators in spans. Count if/elif, loops, handlers, match cases, conditional expressions, comprehension generators and filters, and short-circuit operands after the first. Nest compounds, including try, with and match. An elif continues the current if depth. |
| C++ | Pinned Tree-sitter C++ grammar. Count if/else-if, loops, catch, non-default case labels, ternary and short-circuit operators. Switch and try establish regions without a separate decision. Else continues the original if at the same depth. Analyze both represented preprocessor branches without counting directives as runtime branches. Explicit parser adaptations cover MSTest class/method macros, the Unreal fixture registration/export macros and specific constructs in current native sources that the pinned grammar cannot represent, including the split CLI entry declaration. The compiler remains authoritative. |
| C#, Kotlin and Groovy | Pinned Tree-sitter grammars. Count recognized conditional, loop, catch, case/arm and short-circuit nodes. Switch/when, try, using and lock establish control regions when present. Count lambda/closure bodies independently. |
| Bash and POSIX shell | Pinned Tree-sitter Bash grammar. Include function definitions, if/elif, loops, select, case arms and Boolean chaining. A case establishes a nesting region. |
| PowerShell | PowerShell's AST and tokens, acquired without executing the script. Include named functions and script block expressions. Count condition clauses, loop statements, switch clauses, catch, ternary and Boolean/null-coalescing expressions. Nest control statements, including try. |
| GitHub Actions | Count YAML file lines and parse each Bash, POSIX shell or PowerShell run step using its declared or resolved default shell. Map callable locations back to the workflow. The existing workflow reader masks Actions substitutions for parsing. |
| Dark Hephy definitions and MSBuild XML | Count physical lines. These declarative sources have no measured callable nodes. Parse MSBuild XML for architecture declarations. Dark Hephy definition semantics remain covered by the CLI tests. |

The gate scans tracked source across the checkout, including examples, qualification tooling,
native test fixtures, nested files and new files. The working-tree mode also sees unignored
untracked files. Committed mode reads the Git tree and blob contents directly. The exclusion
inventory in `check_engineering.py` is empty. Untracked Git-ignored build outputs are outside the
candidate. Other declarative configuration, including embedded commands in non-GitHub CI
examples, is outside the callable analysis. Review the source dispatch when adding a language.
A missing analyzer or a syntax failure from a selected analyzer blocks the gate.

## Duplication

Compare entire callable bodies with at least eight physical lines in the callable and 65 body
tokens. Compare within the same source extension. Ignore comments and token trivia, but keep
names, token order and literals. Python uses tokens of AST-unparsed bodies, the Tree-sitter
languages use syntax leaves and PowerShell uses parser tokens. Matching pairs identify both
callables and report the partner's current line. Adding another copy adds distinct pair identities.
The detector covers exact callable-body clones. Review duplicated fragments, alternate syntax,
renamed clones, cross-language duplication and duplicated policy manually.

## Architecture enforcement

The machine-readable [matrix](../python/engineering/ownership_matrix.json) maps native sources, projects and test subjects to domain owners.
Native sources and internal headers go in `src/<project>/private/`.
Exported headers go in `src/<project>/public/`, with `contracts/` for
contract-only access. Declare native tests with their owning subject. A domain test can use
its subject's private headers. Integration tests use public headers and explicitly registered test support. Shared test headers
live under `tests/<project>/support/` and use their `<test_support/...>` key from the native include
settings. A registration identifies the consuming test projects. Private test fixtures stay in
the owning test's private directory.

The source layout check walks candidate paths, including directories implied by files, and
rejects case-folded collisions, misplaced native or Python files, noncanonical names, and
redundant owner prefixes. Working-tree checks include new unignored files. Committed checks
use candidate Git tree paths. The naming rules and retained framework and fixture identities
are described in the [Phase F conventions](naming-and-includes.md#files-and-ownership).

The checker resolves local and canonical internal includes, catches unowned or unresolved
internal declarations, rejects relative escapes, private crossings and public-to-private
includes, and checks direct edges against the matrix. It reports edges participating in
cross-domain include cycles and physical or cross-domain project-reference cycles.
It reads literal reference declarations in tracked MSBuild XML, including nested projects,
and checks ownership and direct dependencies in the shared inventory against the same policy.
Native headers, OS identifiers and concrete-provider identifiers are checked against explicit
inventories. Conditional includes are checked without choosing a host. The matrix lists
the private native units for the managed Windows installer and its fixtures. A listed
file must have one matching private source or header registration under its exact owning
project, with the Windows x64 host and a stated reason. Portable or other provider sources
cannot include those private native headers. Compiled contract targets receive only the
owner's contract dependencies, and portable consumers cannot link an implementation
archive where the matrix grants contracts.

Review compiled include visibility, transitive reliance, new SDK or provider identifiers,
actual composition wiring, generated references, external headers, and MSBuild conditions,
imports, evaluated link commands and archive parity. The syntax check has no compiler's name
resolution or evaluated build graph. The native matrix checks the evaluated build inventory and physical archives on each supported host. The checker
does not establish Natvis behavior, characterize the CLI, or run live qualification.

## Native explicit errors

The same command checks current production C++ for explicit internal error handling in every
health run. Native parity exercises the compiler's discarded-result diagnostics and checks the
CPP-07 compiler modes. See the specific dependency reviews, checked I/O rules, limitations,
and reproduction commands in [CPP-13](cpp-13-explicit-errors.md).

## Debt review

[The baseline](../python/engineering/baseline.json) records measured legacy debt with its
current location, owner, reason and removal task. Its keys combine rule, repository path and
semantic subject. Callable keys include enclosing names where available, C++ parameter type
labels and an ordinal for repeated names. Dependency keys retain the destination. Line
numbers are diagnostic metadata and can move. Review changes affecting overload identities,
anonymous callable order or aliases with the same spelling.

The initial allowance is measured directly from the immutable ENG-01 merge commit
`eef5aa7`. Subsequent checks trust only the baseline committed on the selected main parent.
Each identity has its own cap. Repeated occurrences of one identity are summed. A new
identity, an increase or a retired identity returning fails even if unrelated findings
disappear. A decrease must be reflected in the candidate register in the same PR, and a
resolved row must be deleted. Use `--inventory` for a read-only report of measured values
and representative lines. Preserve and review the ownership and removal metadata when
updating entries. A locally generated inventory cannot authorize added debt.

[The exception register](../python/engineering/exceptions.json) starts empty. For an
exception, propose an entry with the exact finding key, maximum value, line, owner, reason,
removal task, reviewer, review permalink and UTC expiry date in `YYYY-MM-DD` form.
The domain owner and engineering maintainer verify the approval and the expiry in the
register-only PR before merging through protected main. A candidate exception has no effect
until it is present on trusted main. Amendments also require review. The checker validates
metadata, the ceiling and expiry and requires removing an exception when an active finding
is resolved. The protected review workflow supplies approval provenance. At release the
register must be empty even for approvals that have yet to be used.
