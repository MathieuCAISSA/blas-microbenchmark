---
name: known-bugs-check
description: Check every row of blas-microbenchmark's doc/dev/known-bugs.md against the libraries' upstream trackers and latest releases, and propose what changes (a fix released, a bound for bmb_known_wrong, a row no longer declared, the "Last checked" date). Use for a milestone's known-bugs review, or when asked whether a library's known bug is fixed.
---

# Check the libraries' known bugs

`doc/dev/known-bugs.md` is the record: one row per bug, its upstream
reference, the versions affected, the fix, where the code declares it,
and when it was last checked. This skill reads it and the upstream state,
and proposes the changes. It changes nothing upstream, and posts nothing
anywhere but this repository.

## Steps

1. Read `doc/dev/known-bugs.md`: each row's upstream reference
   (`OpenMathLib/OpenBLAS#6214`), "Affected", "Fixed in", "Declared in"
   and "Last checked".
2. For each reference, its state upstream:
   - `gh issue view N -R OWNER/REPO --json state,closedAt,title` and, for
     a pull request, `gh pr view N -R OWNER/REPO --json state,mergedAt`;
   - the pull request that fixed an issue, where the issue names it.
3. For each library in the table, its latest releases:
   `gh release list -R OWNER/REPO --limit 3` (OpenBLAS's tags are `v0.3.N`,
   Kokkos Kernels' `5.N.N`), and the date each came out. A fix merged
   before a release's date is in it; merged after, it is "for" the next.
4. Classify each row:
   - **unchanged**: still open, or fixed for a release not out yet; only
     "Last checked" moves to today and the latest release;
   - **fixed in a release**: the row's "Fixed in" becomes that release.
     The release is then tested before the code changes. Build it and run
     `--verify` on the routine with the bug's arguments, and `make check`
     with it as the backend; give the maintainer the commands. Once it
     passes, add the upper bound in `bmb_known_wrong`
     (`src/c/test_helper.sh`) or `bmb_build.c`, and in "Affected";
   - **no longer met**: no CI job's library is an affected version any
     more, so the declaration goes from the code and "Declared in" says
     `no longer (from <release>)`;
   - **not declared** rows (a path, no wrong result) are checked the
     same way. Their fix changes what is measured, not the tests.
5. Report the classification as a table, row by row, with the evidence
   (state, dates, release). Write the changes on a branch with an issue
   (AGENTS.md, "Working on an issue"): the rows, the bounds, the dates.
   `tests/test_known_bugs.sh` must still pass.

## Rules

- Nothing is bounded on a fix that was not tested on the release that
  carries it: a "fixed for" in a tracker is not a fix in a release.
- A bug found while checking, and not yet reported, goes to the
  `upstream-report` skill first.
- Upstream is only read here. Commenting on an issue, even to say a fix
  works, is the maintainer's call, with the text shown first.
