---
name: milestone-checklist
description: Open a milestone's housekeeping issues in blas-microbenchmark, one per section of doc/dev/milestone.md (documentation, Markdown and lists, MCP and skills, linters and coverage, packaging, known bugs and skips, repository hygiene). Use when a milestone is created, or when asked to set up or refresh a milestone's checklist issues.
---

# Open a milestone's checklist issues

`doc/dev/milestone.md` is the list; this skill only turns it into issues.
Never copy the list from here or from memory: read the file each time, so
that a change made there reaches the next milestone.

## Input

The milestone's title, `X.Y.Z` (as `gh api repos/MathieuCAISSA/blas-microbenchmark/milestones`
lists it). If none is given, ask which; if it does not exist, stop and say
so: creating a milestone is the maintainer's decision.

## Steps

1. Read `doc/dev/milestone.md`. Its sections are its `## ` headings, in
   order; a section's items are the lines after its heading, up to the
   next one, as they are (task-list items `- [ ]`, continuation lines
   included).
2. List the milestone's issues, open and closed:
   `gh issue list --milestone X.Y.Z --state all --limit 200 --json number,title,state`.
3. For each section, the title is `X.Y.Z: <heading>` (for instance
   `1.12.0: Documentation pass`). If an issue with that title is already in
   the milestone, leave it alone and note its number. Otherwise create it:

   ```bash
   gh issue create --milestone X.Y.Z --label maintenance --label "area: project" --title "X.Y.Z: <heading>" --body-file <file>
   ```

   with the body:

   ```markdown
   Part of milestone X.Y.Z's checklist, from doc/dev/milestone.md (section "<heading>").
   Tick each item as it is checked; what one finds is fixed through an issue and a pull
   request of its own, in the milestone, named on the item.

   <the section's items, as they are in the file>
   ```

   The file's relative links do not resolve from an issue, which GitHub
   reads against the issue's URL: rewrite each one to
   `https://github.com/MathieuCAISSA/blas-microbenchmark/blob/main/<path>`,
   the path resolved from `doc/dev/` (`known-bugs.md` is
   `doc/dev/known-bugs.md`, `../../AGENTS.md` the top's `AGENTS.md`).
   Links starting with `http` or `#` stay as they are.

   Write the body to a temporary file and pass it with `--body-file`, so
   that backquotes and `$` reach GitHub as written. Add the `documentation`
   label to the documentation and Markdown sections.
4. Report, for each section, the issue it has: created now, or there
   already.

## Rules

- These are issues in this project's own repository, which its workflow
  opens freely; nothing is posted anywhere else.
- Do not tick items, close issues or change their bodies: the milestone's
  work does that.
- The issues are written in English, as everything in the repository is.
