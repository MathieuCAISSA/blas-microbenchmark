# The libraries' known bugs

Start at [AGENTS.md](../../AGENTS.md).

The bugs of the BLAS libraries that this project declares, so that a
run meeting one is told it, not given a wrong number as a result. A bug
is declared where it is met:

- **`bmb_known_wrong`** (`src/c/test_helper.sh`): a wrong result.
  `--verify` must catch it, and the tests (`make check`,
  `.github/scripts/verify-sweep.sh`) require the message it gives in
  place of a pass. A version that should have the bug and passes fails
  the tests: the rule is then wrong.
- **`bmb_batch_crash`** (`src/c/test_helper.sh`) and **`bmb_build.c`**:
  a call that crashes. The program refuses it before it is made (exit
  77), and its message names the upstream issue.

A bug nobody has reported upstream is reported first (the text is shown
to the maintainer and posted on their go; the `upstream-report` skill,
`.claude/skills/`, holds the steps), and does not go in the list to make
CI green. A bug is declared for the versions it has, up to the
release with the fix once that release is out and tested; until then,
"fixed for" names the release the fix is merged for.

A bug that gives no wrong result and no crash is listed too, when it
changes what is measured (a call that never reaches the library it
should): the code declares nothing for it, and its row says "not
declared", with what shows it.

`tests/test_known_bugs.sh` checks that this table and the code agree:
every upstream reference `src/c/test_helper.sh` and
`src/c/common/bmb_build.c` cite has a row, and every row whose
"Declared in" is neither "no longer" nor "not declared" is cited there. The code cites a bug
by its full reference (`OpenMathLib/OpenBLAS#6214`), the way the table
does.

When a bug is declared, its row goes in with it. When it is fixed in a
release, that release is tested (`--verify` on the routine, `make
check` with the library as the backend), and the bound goes in the code
and in "Affected". When no CI job meets an affected version any more,
the declaration goes, and its row says "no longer" and from when. Each
milestone checks every row against the libraries' latest releases
(#382), and writes the date and the release in "Last checked"; the
`known-bugs-check` skill does the reading and proposes the changes.

| Upstream | Library | What is wrong | Affected | Fixed in | Reported from here | Declared in | Last checked |
|---|---|---|---|---|---|---|---|
| OpenMathLib/OpenBLAS#4905 | OpenBLAS | `?gemmt`, row-major: fills the other triangle | before 0.3.29 | 0.3.29 | no | `bmb_known_wrong` | 2026-12-09, 0.3.34 |
| OpenMathLib/OpenBLAS#5143 | OpenBLAS | `?gemmt`, complex: conjugates in place the operand `op()` takes the conjugate transpose of (B column-major, A row-major) | before 0.3.30 | 0.3.30 | no | `bmb_known_wrong` | 2026-12-09, 0.3.34 |
| OpenMathLib/OpenBLAS#5979 | OpenBLAS | `cblas_?gemm_batch_strided`, column-major: refuses every call and leaves C as it was | 0.3.31 to 0.3.34 | for 0.3.35 (merged 2026-08-16) | no | `bmb_known_wrong` | 2026-12-09, 0.3.34 |
| OpenMathLib/OpenBLAS#6214 | OpenBLAS | `cblas_[cz]gemm_batch_strided`: strides not scaled to (re, im) pairs, wrong from two matrices on | from 0.3.31 | for 0.3.35 (closed 2026-11-02) | yes | `bmb_known_wrong`; upper bound with #332 | 2026-12-09, 0.3.34 |
| OpenMathLib/OpenBLAS#5980 | OpenBLAS | `cblas_?gemm_batch` (`--batch-mode group`), built with `DYNAMIC_ARCH`, small matrices: crashes | 0.3.28 to 0.3.34 | for 0.3.35 (merged 2026-08-16) | no | `bmb_batch_crash`, `bmb_build.c` | 2026-12-09, 0.3.34 |
| OpenMathLib/OpenBLAS#6086 | OpenBLAS | `cblas_?gemm_batch_strided` (`--batch-mode strided`), built with `DYNAMIC_ARCH`, small matrices: crashes | 0.3.31 to 0.3.34 | for 0.3.35 (merged 2026-10-08) | no | `bmb_batch_crash`, `bmb_build.c` | 2026-12-09, 0.3.34 |
| kokkos/kokkos-kernels#3435 | Kokkos Kernels | built with a TPL, `swap`, `rot` and `iamax` never reach it: their `tpl_spec_avail` is declared for other view types than KokkosBlas builds (`HostSpace` for the execution space; an `unsigned long` index for `int64_t`). Their native kernel is measured, not the library | every 5.x so far, `develop` too | open; acknowledged and assigned upstream (2026-12-12) | yes (#380) | not declared: no wrong result; `# path: native` shows it (#370) | 2026-12-14, 5.3.1 |
| kokkos/kokkos-kernels#3442 | Kokkos Kernels | `KokkosBlas::gemm`, one column of B and C, NN, `LayoutRight` with a padded stride: takes that column as a contiguous vector for a GEMV, when its elements are the stride apart. With a TPL or not, as it does so before either; not `BMB_KOKKOS_NATIVE=1`, whose `bmb_kk::gemm` takes only a contiguous column so (#413) | every 5.x so far, `develop` too | open | yes (#413) | `bmb_known_wrong` | 2026-12-14, 5.3.1 |
| kokkos/kokkos-kernels#3432 | Kokkos Kernels | `KokkosBlas::trmm` with `diag = "U"`: multiplies by the stored diagonal. Its own kernel only: a build with a TPL hands trmm to that library (#370), unless `BMB_KOKKOS_NATIVE=1` (#380) | every 5.x so far | for the release after 5.3.1: kokkos/kokkos-kernels#3434, merged into `develop` 2026-12-10, tested on 5.3.1 | yes (#369) | `bmb_known_wrong` | 2026-12-14, 5.3.1 |
