# What each milestone leaves clean

Start at [AGENTS.md](../../AGENTS.md).

A milestone adds features; this list keeps what surrounds them true: the
documentation, the files that list what the code has, the tools, the
packaging, the known bugs and the repository itself. It used to be checked
once, at release time ([release](release.md), step 0), when a
milestone's worth of changes had piled up and what the check found
delayed the release. Now each milestone carries one issue per section
below, opened when the milestone is created and ticked as it goes. The
release's check-up is then that those issues are closed.

The issues are opened from this file by the `milestone-checklist` skill
(`.claude/skills/milestone-checklist/SKILL.md`): one per `##` section,
titled `<milestone>: <section>`, its items as the issue's task list. It
leaves alone a section that already has its issue in the milestone. This
file is the only copy of the list: a change to what a milestone checks
is made here, and the next milestone's issues carry it. What an item
finds is fixed through an issue and a pull request of its own, in the
milestone, and the item says which.

Each item says how it is checked: a command, or the files to read. A
cross-read is done by someone, or an agent, who did not write the
changes.

## Documentation pass

- [ ] The README against the programs: the backends table, the Quick
  start, every feature the milestone added (`git log` since the last
  release, the `[Unreleased]` CHANGELOG).
- [ ] The man pages: every option the programs take is there
  (`test_man_options.sh`), and DESCRIPTION, THREADS, ENVIRONMENT,
  OUTPUT and the JSON fields say what the milestone changed.
- [ ] The site's guides (`man/site/*.html`): each against the code,
  its commands run (`test_man_html.sh` checks they exist and take those
  options, not that they do what the text says).
- [ ] `doc/dev/*.md`: each file whose code the milestone touched
  ([AGENTS.md](../../AGENTS.md)'s map says which).
- [ ] `CHANGELOG.md`'s `[Unreleased]` says everything a user would
  notice, each entry with its issue.
- [ ] Examples showing output (the README's Quick start,
  `man/site/first-run.html`): regenerated with this version, or left to
  [release](release.md) step 3 with a note here.

## Markdown files and lists

- [ ] Every `.md` read once: README, AGENTS.md, CONTRIBUTING.md,
  `.github/SECURITY.md`, `.github/REVIEWS.md`, `doc/dev/*.md`, the
  packaging READMEs, the skills.
- [ ] Links resolve: `tests/test_doc_links.sh` for the relative ones;
  the external ones by hand (or a link checker, once one runs, #382).
- [ ] The lists that follow the code agree with it. Backends:
  `configure`'s `--with-blas-backend`, the README, the man page, the site's
  `backends.html` and `install.html`, [backends](backends.md),
  [CI](ci.md). Routines: `src/c/routines.txt` (`tests/test_routines.sh`)
  and what the prose says of them. CI jobs: [CI](ci.md). Tests and the
  layout: AGENTS.md's tables.
- [ ] Spelling, in the prose and the comments (codespell, once it runs).

## MCP server and skills

- [ ] `src/mcp/bmb_mcp.py`'s tools against the programs: an option or
  an output field the milestone added is offered, or left out with a
  reason.
- [ ] `skills/*/SKILL.md` against what the programs do now: their
  options, their outputs, the backends.
- [ ] Their tests pass and cover what changed (`src/mcp/test_bmb_mcp.sh`,
  `man/test_man_skills.sh`, `tests/test_plugin.sh`).
- [ ] `.claude-plugin/plugin.json`'s description still says what the
  plugin does.
- [ ] Does anything the milestone added call for a new MCP tool or a
  new skill, for users (`skills/`) or for the maintainer
  (`.claude/skills/`)? Say which, or why not (1.12.0 added two
  maintainer skills, #408 and #409, from what its known bugs took).

## Linters, coverage and code scanning

- [ ] `make lint` with every linter installed, `BMB_LINT_STRICT=1`:
  nothing found.
- [ ] Each `.c` and `.cpp` that tests a macro from `config.h`
  (`HAVE_*`, `BMB_*`) includes `config.h` first, directly or not (#370
  found one that did not; a `make lint` check would do it).
- [ ] Codecov, per directory (`src/c/common`, the levels, `src/c/kokkos`,
  `src/c/netlib`): each uncovered line tested, or excluded with a reason
  (`GCOVR_EXCL_*`, `tests/test_coverage_exclusions.sh`).
- [ ] Dead code: a run of cppcheck with `--enable=unusedFunction` over
  `src/c`, or the coverage report's functions never called.
- [ ] No open CodeQL alert on `main`
  (`gh api 'repos/MathieuCAISSA/blas-microbenchmark/code-scanning/alerts?state=open&ref=refs/heads/main'`).
- [ ] OpenSSF Scorecard's findings read (its code-scanning alerts).
- [ ] The tools pinned outside Dependabot's reach: the linters `ci.yml`
  installs with pip (ruff, actionlint-py, hadolint-bin), each against its
  latest release.

## Packaging

- [ ] Spack (`packaging/spack`): `BACKENDS`, `requires` and `conflicts`
  for what the milestone added; its CI legs green.
- [ ] Docker: its backends, and why not the others; the base image.
- [ ] ReFrame (`packaging/reframe`): `ROUTINES`, its variables, its
  README.
- [ ] The release workflow's backends and images ([packaging](packaging.md)).

## Known bugs and skips

- [ ] Each row of [known bugs](known-bugs.md) against the library's
  latest release (the `known-bugs-check` skill does the reading): is the upstream issue closed, and in which release is
  the fix? That release tested (`--verify` on the routine, `make check`
  with it as the backend); the bound added to the code and the row; a
  bound no CI job reaches any more dropped, its row "no longer"; "Last
  checked" updated. A bug met and not yet reported is reported upstream
  first (the text shown to the maintainer, posted on their go).
- [ ] Each skip the tests take: `make check`'s `SKIP:` lines on each CI
  job, `verify-sweep.sh`'s `skip` lines, the `exit 77`s in the tests.
  The reason of each still holds (a tool now on the runner, a library
  that now has the extension, a routine Kokkos Kernels now gives, a CI
  image that changed); a skip without one goes, and AGENTS.md's list of
  the allowed skips follows.

## Repository hygiene

- [ ] `main` green: CI, CodeQL, the site (`gh run list --branch main`).
- [ ] The required checks are `ci.yml`'s jobs, `coverage` aside (the
  branch protection's list), new jobs added.
- [ ] No pull request left open, Dependabot's included; no branch left
  on GitHub (`delete_branch_on_merge`), and local ones pruned
  (`git fetch --prune`; `git branch --merged origin/main`).
- [ ] Every open issue has a type label and an area label, and a
  milestone or a note saying why it waits.
- [ ] The milestone's issues closed, or moved to the next one with a
  comment.
- [ ] `make check`'s slowest tests looked at (each `.log`'s time).
- [ ] The authors' addresses as git records them (`.mailmap`).
