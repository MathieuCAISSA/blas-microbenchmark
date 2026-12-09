---
name: upstream-report
description: Report a bug found in a BLAS library (OpenBLAS, Kokkos Kernels, BLIS, MKL...) to its upstream tracker for blas-microbenchmark, with a minimal reproducer, checked against the development branch, the final text shown to the maintainer and posted only on their go. Use when a benchmark or --verify finds a library computing wrong, crashing, or not doing what it should.
---

# Report a library's bug upstream

The project reports the bugs it finds before declaring them
(`doc/dev/known-bugs.md`): a library is told, not worked around in
silence. Two reports of 1.12.0 are the model:
kokkos/kokkos-kernels#3432 and #3435.

## Steps

1. **Make sure it is the library's.** Reproduce with `--verify` at a
   tiny size and the arguments that show it; rule out this project's
   layer (the CBLAS shims in `src/c/netlib`, `src/c/kokkos`) by reading
   what it passes. Note the library's version (`--version`), how it was
   built (TPL, `DYNAMIC_ARCH`, threading) and the machine.
2. **Search the tracker** for the same bug, open or closed
   (`gh search issues --repo OWNER/REPO "<routine> <symptom>"`, the
   releases' notes). If it is known, the work is a comment there, not a
   new issue.
3. **Check the development branch.** Read the code there
   (`gh api repos/OWNER/REPO/contents/<path>?ref=<branch>`), or build it.
   A bug already fixed there is not reported. Say in the report that the
   code is unchanged on that branch.
4. **Write a minimal reproducer**: one short file against the library's
   own API, not this project's. Build it and run it here, and paste its
   real output, never an expected one. Where the code shows the cause (a
   trait, a condition), say so, with the files, and check it: a small
   program showing the trait or the branch.
5. **Write the text**, plainly:
   - what is wrong, and what was expected;
   - the reproducer and its output;
   - the versions, build options and machine;
   - the cause as far as understood, hedged where it is a reading;
   - an offer to test a fix;
   - at the end, the AI-transparency note: "(Found and drafted with the
     help of Claude, an AI assistant, and checked and reviewed by me.)";
   - no @-mention of anyone unless the maintainer asks; a link to a
     related issue is enough.
6. **Show the exact final text** to the maintainer, title included, and
   post only on their explicit go. A change they ask for is shown again
   before posting. Post once, then check it was not posted twice.
7. **Record it here**:
   - its row in `doc/dev/known-bugs.md`;
   - its declaration in the code, where it gives a wrong result or a
     crash (`bmb_known_wrong`, `bmb_batch_crash`, `bmb_build.c`), cited
     by its full reference;
   - "not declared" where it only changes what is measured;
   - the docs that describe the behaviour.

## Rules

- Public text outside this repository is never posted without the
  maintainer's go on its final wording.
- Personal details (an e-mail address) go in a report only when the
  maintainer gives them for it.
- A report goes out as an issue of its own when it is a new bug; a
  follow-up on an existing one is a comment there.
