# AGENTS.md

Guidance for AI coding agents (and humans) working on this repository.

## What this is

BLAS microbenchmarks, structured like [osu-micro-benchmarks](https://mvapich.cse.ohio-state.edu/benchmarks/):
one small executable per BLAS routine, sharing a common option/timing/output
layer (`src/c/common`), built with Autotools. The user-facing documentation
is [README.md](README.md) (install and a first run), the man pages in
`man/` (everything else) and the guides of the site, in `man/site/`; see
[doc/dev/documentation.md](doc/dev/documentation.md). This file covers
working from a git checkout.

It holds what every change needs: building, the branch and pull request,
the tests, the layout, the code style. The rest is in `doc/dev/`, one
file per part of the project; read the one for the part you touch before
changing it:

| If you touch | Read |
|---|---|
| a benchmark, `src/c/common`, timing, rates, `--verify` | [doc/dev/benchmarks.md](doc/dev/benchmarks.md) |
| `configure.ac`, a BLAS library, `bmb_threads.c`, `bmb_build.c`, `bmb_machine.c`, `src/c/netlib`, `src/c/mkl`, `src/c/kokkos` | [doc/dev/backends.md](doc/dev/backends.md) |
| `bmb_report`, `bmb_suite`, `bmb_mcp`, `src/report`, `src/suite`, `src/mcp`, `doc/images` | [doc/dev/report.md](doc/dev/report.md) |
| the README, `--help`, `man/`, the site, `skills/` | [doc/dev/documentation.md](doc/dev/documentation.md) |
| `.github/` | [doc/dev/ci.md](doc/dev/ci.md) |
| `packaging/`, `spack-repo-index.yaml`, `.claude-plugin/` | [doc/dev/packaging.md](doc/dev/packaging.md) |
| the version, a release | [doc/dev/release.md](doc/dev/release.md) |
| a milestone, created or closed | [doc/dev/milestone.md](doc/dev/milestone.md): its checklist issues, one per section, opened by the `milestone-checklist` skill (`.claude/skills/`) when it is created |
| a library's bug (`bmb_known_wrong`, `bmb_batch_crash`, a warning in `bmb_build.c`) | [doc/dev/known-bugs.md](doc/dev/known-bugs.md): its row goes in with it, cited by its full reference; reported upstream first, with the `upstream-report` skill, and checked each milestone with `known-bugs-check` (`.claude/skills/`) |

## Build & test

A git checkout has no `configure` yet — `./autogen.sh` (a one-line wrapper
around `autoreconf -fi`) generates it. Release tarballs ship it
pre-generated, so end users skip this step; see README.md.

```bash
sudo apt-get install -y autoconf automake libtool libopenblas-dev pkg-config
sudo apt-get install -y libblis-openmp-dev   # optional, for --with-blas-backend=blis

./autogen.sh
mkdir -p build && cd build   # out-of-tree build keeps the source tree clean
../configure
make
make check       # unit tests + one smoke test per benchmark
make lint        # the linters CI runs (#374); says which it skipped
```

NVPL and ArmPL (aarch64-only) aren't installable here on x86_64, nor
FlexiBLAS on Debian or Ubuntu; see their CI job steps in
`.github/workflows/ci.yml` for the exact `--with-blas-backend=nvpl`,
`=armpl` and `=flexiblas` setup (FlexiBLAS's runs in a Fedora container).
MKL (`=mkl`) comes from Intel's apt repository: `.github/scripts/install-oneapi-mkl.sh`
installs it (sudo, several GB). AOCL-BLAS (`=aocl`) has no package: build
AMD's sources as the `aocl` job does, then `AOCL_ROOT=<its prefix>
../configure --with-blas-backend=aocl`. Kokkos Kernels (`=kokkos-kernels`,
#367) neither: build Kokkos and Kokkos Kernels 5.x with CMake (or
`spack install kokkos-kernels +openmp`), then `../configure
--with-blas-backend=kokkos-kernels KokkosKernels_ROOT=<prefix>
Kokkos_ROOT=<prefix>`.

After changing any `configure.ac`, `Makefile.am` or `src/c/routines.txt`,
re-run `./autogen.sh` before `../configure`/`make` — stale generated
`Makefile`s will otherwise silently ignore your edits.

`make distcheck` (from the build directory) validates the dist tarball and a
clean VPATH build; run it before anything that touches `configure.ac`,
`Makefile.am` files, or adds/removes source files.

## Working on an issue

Every change starts from an issue — open one if there is none — and
reaches `main` through a pull request, never by a direct push:

```bash
git fetch origin
git switch -c issue-<N>-<short-name> origin/main   # e.g. issue-3-cpu-frequency
# ... commits, each one building and passing make check ...
git push -u origin issue-<N>-<short-name>
gh pr create --fill          # the body says "Closes #<N>"
# while CI runs: review the diff against .github/REVIEWS.md, post it on the PR
gh pr checks --watch         # every required check must pass
gh pr merge --merge          # a merge commit keeps the detailed commits
```

- One issue, one branch: work that turns out to be two things becomes two
  issues. Small issues of one area may share a branch and a pull
  request, which closes each (`Closes #a`, `Closes #b` on lines of their
  own): a run of CI each costs more than it checks (#305).
- Every pull request is reviewed against [REVIEWS.md](.github/REVIEWS.md), and
  only against it: each section *ok* or what is wrong, posted on the pull
  request (`gh pr comment`) while CI runs. Fix what it finds before
  merging. A bug a review should have caught adds an item to it.
- `main` is protected: a pull request cannot be merged until every
  required check passes, and `main` cannot be force-pushed or deleted.
  Every job of `ci.yml` is required except `coverage`, which has no
  threshold, and so are `fuzz.yml`'s two. On a pull request that changes documentation only, the
  jobs that build and test a library are skipped, which passes them
  ([CI](doc/dev/ci.md)). CodeQL is not required: its pull request check fails on a
  new alert in the diff, and its run on `main` while any alert is open
  ([CI](doc/dev/ci.md#static-analysis)). Wait for that check too before
  merging: GitHub lets a pull request through while it still runs, and
  #184 brought an alert to `main` that way (#194). A new job is added to the required checks
  (branch protection settings) when it merges. The repository
  deletes a branch once its pull request is merged; the issue closes
  itself through "Closes #N".
- A green pull request is merged as it is, not updated from `main` and
  run again (#305): the runs queue for an hour when several are open, and
  chaining them made a merge wait for every one before it. When GitHub
  reports a conflict, merge `main` into the branch, resolve, and let CI
  run. When `main` changed the same files since the branch left it,
  merge the branch onto `main` locally and run the tests of those files
  before merging. After every merge, `main`'s run checks the result; one
  that fails is fixed before anything else is merged.
- Dependabot's pull requests (the actions, the Docker image's base) go
  the same way: merge them once CI passes. One that moves the image to
  another Ubuntu release, rather than to a new digest of the same one,
  is a choice: ask first (#91 moved it to 26.04).
- The repository's administrator can still push to `main` directly; that
  is for emergencies, not for work.

## Tests

Everything runs under `make check`, through Automake's test driver: a test
is a program or a `sh` script that exits 0 (pass), 77 (SKIP: something it
needs is missing here) or anything else (fail). Each one leaves its output
in `<name>.log` next to it in the build tree, and the directory's
`test-suite.log` gathers the failures. To run just one, or a few:

```bash
make -C src/report check TESTS=test_bmb_report_js.sh
make -C src/c/common check TESTS='test_bmb_options test_bmb_machine'
```

To see which lines of the C code the tests never reach, build with
coverage in a directory of its own and run `gcovr` (`apt install gcovr`)
over it; the `coverage` CI job does the same on every pull request (see
[doc/dev/ci.md](doc/dev/ci.md#coverage)):

```bash
mkdir -p build-cov && cd build-cov
../configure CFLAGS="-O0 -g --coverage" LDFLAGS="--coverage"
make && make check
gcovr --root .. src --exclude '.*/(test|fuzz)_[^/]*$' --exclude-throw-branches --html-details cov.html --print-summary
```

`cov.html` shows each file line by line. There is no threshold: read it
for paths no test takes, then decide whether one should. A line no test
can reach in the coverage jobs' builds (OpenBLAS, Netlib, BLIS, oneMKL, Kokkos Kernels, on glibc
Linux) is excluded where it is, with gcovr's marker and its
reason (`/* GCOVR_EXCL_BR_LINE: uname() cannot fail ... */`; see
[doc/dev/ci.md](doc/dev/ci.md#coverage)); one nobody wrote a test for gets
the test.

| Where | Test | What it pins down |
|---|---|---|
| `src/c/common` | `test_bmb_options` | the CLI parser: sweep forms, ceilings, the point cap, each refused by every sweep option (`-v`, `-m`, `-M`, `-K`, `-t`), a list past the cap, a sweep longer than any, an option without its value, an unknown one, `--label`, `--verify` on by default and `-C`, `--layout`; how a sweep is described in a warning, a point that does not fit left out whole; and the backend name FlexiBLAS's library is given, kept to safe characters, down to buffers too small for it; the OpenBLAS versions whose batch calls crash on small matrices (#330), read from version strings, `.dev` and `DYNAMIC_ARCH` as a word included; `--cache` hot or cold, the last one given winning; `--fill` by its name, in lower case, the pattern by default; `--input NAME=FILE[,FILE...]`, the name in upper case, each operand once with as many files as the others, none empty, refused with `-v`, `-m`, `-M`, `-K` or a `--batch-count` past 1; `--align` a power of two from 8 to 2 MiB, `--ld-pad` up to 65536, each refused past that; `-K`, GEMM's K, unset without it and given by either name; `--trans`, `--uplo`, `--side`, `--diag`, their letters in either case, stored upper, anything else refused; `--batch-count` from 1 to 1000000, `--batch-mode` by its name; `--peak-gflops` and `--peak-gbs` above 0 and up to 10^6; in an ILP64 build, `-v` past `INT_MAX` up to `SIZE_MAX / 32`; `--warmup-time`, `--min-time`, `--max-spread`, `--max-time` as plain decimals within their bounds (no sign, exponent, `inf` or bare point), a `--min-time` past `--max-time` refused |
| | `test_bmb_verify` | what `--verify` rests on: the reference products on hand-worked matrices, stored row- and column-major, real and complex, double and single, every shape (both triangles, their strict parts, symmetric and Hermitian halves of either, triangles transposed, conjugate-transposed or with a unit diagonal), the comparison and its message, the two tolerances, the slack `--fill subnormal` adds (one smallest subnormal off passing, a result flushed to zero still failing), the probe vector, the two corruption hooks and the skip hook, off when empty or 0 |
| | `test_bmb_fill_s`, `test_bmb_fill_d` | the fill most operands get (`bmb_fill`), in single and double precision: each element's multiply and subtract rounded apart, as the formula reads, an exact 0 every hundred elements, whatever the build (#340: `configure` turns off the multiply-adds GCC and Clang fuse by default, which `-march` made of it); the other fills of `--fill` (#335): random values in range on a grid of 2^-24, the same twice, their own for each operand; subnormal ones, the pattern scaled, whose products are subnormal and not zero, or each subnormal alone; zeros; the right-hand sides of the solves (`bmb_fill_rhs`) under each; `--input`'s values (#336) copied by `bmb_operand()` where a routine stores them, row- or column-major, the padding zero, the fill where no file gives the operand |
| | `test_bmb_input` | the reader of `--input`'s files (#336): SHA-256 against the standard's vectors, a million bytes fed one at a time; Matrix Market's dense files, real, integer and complex, general, symmetric, skew-symmetric and Hermitian expanded, read column by column; NumPy's, float64, float32, complex128, complex64, C and Fortran order, a vector of one dimension, versions 1 and 2; every refusal: another extension, a missing file, a sparse one, a field or symmetry not read, a symmetric one not square, sizes of 0, past an int or not numbers, fewer or more values, NaN, a value with letters after it, big-endian, integers, three dimensions, a NumPy file cut short |
| | `test_bmb_bench` | the driver refuses a benchmark without a check under `--verify` (on by default), before any call, and runs it with `-C`: a stub, since every real benchmark has its check; the quartiles on samples chosen to give R's values, one sample read no further than itself; `--cache cold` on stubs that count what is done to their copies: as many as the x86 fixture's L3 calls for, from `footprint()` or half of `bytes()`, called round robin, each restored after its call and after `--verify`'s, all torn down, at most 16384, refused for a benchmark that says nothing of its operands; on a stub whose calls take 200 us, `--warmup-time` once a thread count, `--min-time` and `--max-time` in the calls they allow, `--max-spread` judged at 10 samples or `-i`, then at each doubling, on a clock the test moves itself so that no load can spread the samples; on short calls, 100000 samples at most, `-i` past it kept; each level's default size, and `-m` over it |
| | `test_bmb_print` | the output layer's corners no benchmark reaches: a CSV column name from a label with any character around its words, a routine without an operation count, a stream already in error; the run lines and block: a command line with a quote, a newline and an empty word quoted for a shell and written word for word in the JSON, the program by its name, `-b` or none, singulars and plurals, a variable's value with a space; the operands line and fields, the padding only for a routine with a matrix; the warm-up time and sampling targets in the run line and block, the samples column only with `-T` or `-e` |
| | `test_bmb_machine` | the machine probe, run over fake `/proc` and `/sys` trees in `fixtures/machine/` — including the aarch64 CPU string that must never change form, the frequency governor and turbo with the advice they get, and the CPUs the process may use under an affinity and cgroup quotas — and over trees it generates for what kernels rarely write: cache sizes in bytes, M and G, a missing file, an empty governor, malformed CPU lists and `cpu.max` lines, an affinity listed or, longer than its field, left out, a cgroup path too long, a turbo switch reading neither 0 nor 1, cgroup v1 lines only, each read as unknown; the first processor's name, eight caches at most, sixteen governors at most, those that do not fit left out whole; the last-level cache, an instruction cache above it not taken, nor a lower level listed after it |
| | `test_bmb_star` | the CPUs `--star` pins its instances to, over generated sysfs trees: the first of each core in the affinity, whether its threads are numbered side by side or a core apart, only the affinity's, no more than asked for; `thread_siblings_list` before Linux 5.6, a CPU whose core cannot be read a core of its own, and one whose core holds a CPU chosen passed over even when that one's list was unreadable; an affinity that is not a CPU list, none; outside an instance, nothing to agree on; the list of the CPUs the results give, consecutive ones as a range ("0-3,8"), what does not fit its buffer left out whole |
| | `fuzz_bmb_options` | the parser on inputs nobody wrote: a libFuzzer target (an argv per input, split on NUL bytes) that holds whatever the parser accepts to what the benchmarks rely on — points between 1 and the size ceiling, at most 256, a printable label, the output format a `.json` file implies, an alignment `posix_memalign()` takes, a padding that keeps a size within an `int`, times and a spread within their bounds — and `bmb_range_describe` to its buffer; here it replays its seed corpus (`fuzz/bmb_options/`), and the `fuzz` CI job fuzzes it with ClusterFuzzLite |
| | `test_kokkos_cblas` | (kokkos-kernels only; its source is in `src/c/kokkos`) the CBLAS layer over KokkosBlas against plain loops: its views end where n does, each thread count on an instance of exactly that many threads, the path a call takes watched (no call, none; ddot and column-major zher the TPL where there is one; row-major zher the kernel, which the TPL hands it back to; a watch started twice), gemm's alpha 0, K 0 and one column in either order, iamax and swap of no element, no instance before the first point (#421), and the version string names both versions, the execution space, and the TPL and its library |
| | `test_netlib_cblas` | (netlib only; its source is in `src/c/netlib`) the row-major → column-major shim against naive references, and what only column-major calls pass through as is (a lower triangle, the right side, a conjugate transpose) against the same call row-major on the same memory; a unit diagonal |
| `src/c` | `test_bmb_verify.sh` | every benchmark passes `--verify` at several sizes, shapes and thread counts, in both storage orders where it has a matrix, padded or not (`--ld-pad`), GEMM with a K of its own (`-K`) and with one column of B and C (`-M 1`, #413), every combination of the arguments each routine takes (`--trans`, `--uplo`, `--side`, `--diag`; gemmt's two `--trans` with either `--uplo`), an extension the library lacks passed over, a known bug of the library's (`bmb_known_wrong`: OpenBLAS's gemmt before 0.3.30, Kokkos Kernels' trmm under `--diag U` and its gemm of one padded row-major column) required to be caught as such rather than to pass, and each one's check catches a corrupted result: exit 2, a message, no results file; and, for every routine that updates its operands, the check fails when its call is skipped (`BMB_VERIFY_SKIP`, #239); a run with no option is checked, one with `-C` is not |
| | `test_bmb_threads_env.sh` | the thread-count environment variables of the backend built (read from `config.h`), in its order: used without `-t`, overridden by `-t` with a warning when they disagree, ignored with a warning when not a number of threads (down to one too large for an `unsigned long`), another backend's not read, a `-t` list never equal to one; the count checked in the table and the JSON; more threads than the CPUs the process may use warned about, in whatever order `-t` gives them, one CPU in the singular; on a backend with one thread only (a Kokkos without OpenMP), `OMP_NUM_THREADS=8` and `KOKKOS_NUM_THREADS=8` left aside, one thread run, the rest skipped (#415) |
| | `test_bmb_batch.sh` | `-b` cannot batch the triangular multiplies and solves (trmv, trsv, tpsv, tbsv, trmm, trsm, every precision in the table), whose operand is restored before every call: one call per sample (`calls_per_sample`, and the run block's `batch`) and a warning; another routine keeps its `-b` |
| | `test_bmb_ignored_options.sh` | an option a routine has no use for (`--layout` and `--ld-pad` on a vector routine, `--ld-pad` on a packed matrix, which records no padding then, `-v`, `-m`, `-M`, `-K` where they do not apply) is ignored with a warning naming it, and none where it applies; an argument a routine does not have (`--trans`, `--uplo`, `--side`, `--diag`), or a letter it does not take, is refused before anything is measured |
| | `test_bmb_alloc_failures.sh` | every allocation a benchmark makes (setup, `--verify`'s check, the timing buffer, the results), made to fail in turn, `posix_memalign()` included, by a preloaded library (`bmb_failalloc.c`, built for `make check` only): exit 1 and "out of memory", never a crash; SKIPs under AddressSanitizer and outside glibc; dgemm under `--cache cold` too, its list of copies and a copy's setup with the others made, and in a group call where the library has one, its arrays of pointers |
| | `test_bmb_colors.sh` | errors in red and warnings in yellow on a terminal (a pseudo-terminal from `script(1)`), plain with `NO_COLOR` set or when stderr is a file; SKIPs without `script` |
| | `test_bmb_cache.sh` | `--cache cold` on real benchmarks over a generated machine with a 64K last-level cache: the copies ddot, dgemm and dtrsm take, from their bytes or their footprint, 1 once the operands alone are past it, in the table, the CSV and the JSON, dtrsm checked by `--verify`, every benchmark run cold and checked; hot by default, without copies; at most 16384 with one warning, on the x86 fixture; refused where the cache size cannot be read |
| | `test_bmb_fill.sh` | `--fill` (#335) on every benchmark: each fill in both layouts checked by `--verify`, and a corrupted result caught under each; every benchmark's operands changed by `--fill random`, the reference of its result another than the pattern's (#352); the fill in the text and the JSON, the pattern by default; dgemm's result another under random than under the pattern, the same twice, tiny under subnormal; an unknown fill refused |
| | `test_bmb_input.sh` | `--input` (#336) on every benchmark, its family's operands from tiny files the test writes, in both layouts, checked by `--verify`, a corrupted result caught; GEMM, GEMV and SYRK transposed, TRSM and SYMM on the right, SPMV, TPSV and TBSV on the lower triangle; ddot of 1, 2, 3 and 4, 5, 6 found to be 32 from `.mtx` files and from `.npy` ones, a float64 file into sdot said to be rounded; two sets, two points, their sizes the files', each point's set and each file's SHA-256 in the text, the CSV and the JSON; idamax on a tie, the first; a band's K read from it; every refusal before anything is measured (a size option or a batch with it, files that disagree, an operand the routine lacks, as many files missing, a name given twice, a size missing, a rectangle for a square, a matrix for a vector, complex values for a real routine, a sparse file, NaN, more than half the memory) |
| | `test_bmb_counts.sh` | every routine's FLOPs, bytes (levels 1 and 2) and footprint (level 3) are the BLAS conventions to the unit, at odd sizes and one large one, written in the test from the operation, the element's size and whether it is complex; none declared where none belongs (copy and swap's FLOPs, level 3's bytes); GEMM's under `-K` too, each point saying its K, and batched, GEMV's transposed, and on the right side trmm's, trsm's, symm's and hemm's; read under `BMB_COUNTS`, which writes them instead of measuring, and which an extension the library lacks (axpby, gemmt, sbgemm) still answers; sbgemm's under `-K` too, A and B in 2 bytes and C in 4 |
| | `test_bmb_gemm_batch.sh` | batched GEMM (#159): the four GEMMs in each `--batch-mode` the library has (from `config.h`), every matrix verified in both layouts, transposed or not, a corrupted one caught; a mode the library is known to get wrong (`bmb_known_wrong`: OpenBLAS's strided batch) caught as such; a mode it has not skipped (exit 77, a message, nothing measured); a batch of small matrices the library would crash on refused the same way, with the upstream issue, and one past 100^3 measured (`bmb_batch_crash`: OpenBLAS 0.3.28 to 0.3.34 with `DYNAMIC_ARCH`, #330); the count and mode in every output; one matrix in a loop by default; the options refused by a routine without a batched form; a batch too large for `size_t` refused |
| | `test_bmb_star.sh` | `--star` (#173) on ddot at small sizes: more instances than cores refused, saying how many cores; two instances: a `# star:` line, rows at 2, the CPUs in the JSON, and a GFLOP/s that is two instances' work over the time; one instance a core without `-t`; a wrong result told once, by instance 0, naming its CPU, exit 2; `BMB_COUNTS` starting nothing; no star line without it; an instance killed mid-run stopping the run, exit 1, said, none left running (with `pgrep`); SKIPs on one core |
| | `test_bmb_levels.sh` | every benchmark declares the level of its directory, whose default size it takes: read from the source its level's `Makefile.am` builds it from, its own or its family's, nothing run |
| | `test_bmb_kernels.sh` | the kernels the library's dispatch chose, for the backend built (from `config.h`), the same in `-V`, the text and the JSON; `OPENBLAS_CORETYPE` and `MKL_ENABLE_INSTRUCTIONS` followed where the library takes them; nothing for a library that does not say |
| | `test_bmb_path.sh` | the path the calls took (#370), Kokkos Kernels' kernels or its TPL's library, the same in the table, the CSV and the JSON: ddot and dgemm the build's, zher row-major the kernel even with a TPL, `--star` passing it on; `BMB_KOKKOS_NATIVE=1` (#380) the kernel for ddot, dgemm and zgemm, recorded, `=0` the build's, refused where `configure` found no dispatch class of the shape called, and any value but 1 or 0 (#415), both before anything is printed; a Kokkos Tools library (`bmb_kokkos_tool.c`, through `KOKKOS_TOOLS_LIBS`) sees every call, the watched one and the timed ones (#415); nothing for a backend with one path |
| | `test_bmb_write_errors.sh` | a run whose results cannot be written fails and says so: a `-o` file that cannot be opened, a full disk (`/dev/full`) under `-o` in JSON and CSV, small or larger than the stream's buffer, or on stdout |
| | `test_bmb_output_formats.sh` | txt/csv/json output, provenance lines, an escaped label, a CPU name with a quote, a backslash and a control character escaped in the JSON; the frequency line, fields and warning on the fixtures (`BMB_MACHINE_ROOT`); the median and quartiles after `-s`'s columns, against 1, 2 and 3 samples, the IQR in the table; the run lines and block: command, samples, compiler, a variable set, the affinity of a fixture; the operands line and fields, `-a 4096 -p 8` in them; a `-T` run: more samples than `-i`, in a column before the copies; GEMM's K under `-K`, a third dimension in every format, none without it; a given peak in every format, as typed, none without; the width of the library's integers in the JSON, and a line of its own in an ILP64 build; sbgemm's types, bf16 into fp32, in the table and the JSON where the library has it, none for dgemm; the arguments a routine takes, defaults included, in every format, none for one that takes none |
| `src/c/level{1,2,3}/<precision>` | `test_bmb_<routine>.sh` | each benchmark runs and prints the expected rows (`test_helper.sh`), a median never faster than the time; an extension of the BLAS (axpby, gemmt, sbgemm) the library lacks skipped, the program saying which call is missing; those of the double-complex routines with a matrix (zgemm, zgemmt, zgemv, zhemv, ztrsm and the others) also have the sizes whose complex matrices would wrap `size_t` refused before anything is allocated, one per matrix that could, and dgbmv's a band of 2K + 1 diagonals past an `int` |
| `src/c/level1` | `test_bmb_size_limits.sh` | sizes that would wrap `size_t` are refused; a vector past `INT_MAX` too, but in an ILP64 build (#172), which takes one past 2^31 (checked under `BMB_COUNTS`, never run) and refuses one past `SIZE_MAX / 32` |
| `src/c/level3` | `test_bmb_square_default.sh` | without `-M` dgemm's sweep is square; with it, a grid |
| `src/report` | `test_assemble.sh` | `assemble.awk`: byte-for-byte copy, and each refusal |
| | `test_bmb_report.sh` | `bmb_report`: what it refuses, a terminal for its page (through `script(1)`) and a directory it cannot read in full among it, `--` before a file named with a leading `-`, a peak that is not a number above 0 and up to 10^6 among it, a valid one in the page as a JSON number, a directory: every result under it at any depth, in name order, with a file after it, refused without a result, with a file that is not one or a name with a newline, that the page is self-contained, and that its `LEVEL` table lists every benchmark built, in its level |
| | `test_bmb_report_render.sh` | the page in a real browser: every chart draws; the Verified and Frequency columns; a series run four times gets its band, the noise test and a raw row per run; three versions of a library get a history; files with a run block get the Run column and the samples' band; the kernels the library chose, beside it; a roofline with its roofs, a level 3 peak line, the percentages in the raw data, and where the peak came from; each routine's section linked from its summary tile and from the list of routines by level; dcopy's bandwidth as a line, its note citing it alone, no percentage in a level 2 row; a `-K` sweep at one M x N charted against K; a band charted against N at one K; on a second page (#291), series named by `--trans`, `--uplo` and a batch, a packed, a complex and a single-precision routine, and `bmb_report`'s peak doubled in single precision |
| | `test_bmb_report_js.sh` | the page's logic, unit by unit (`test_report.js`), including the Mann-Whitney p-values against an independent count; a cold series kept apart, in the charts and the history; a series of another fill too (#335), named by it; one of operands from other files (#336), named by a hash of their SHA-256s, the same files in any order of their operands one series, a history of its own; a padded series kept apart too; a `--star` series kept apart, named so, its CPUs in the Run column, its rate judged by as many cores' peak; a bf16 GEMM's section knowing its types, and judged by its results' peak, not `bmb_report`'s double one; the kernels a series ran, listed, not splitting it; Kokkos Kernels' paths (#370), native, via its TPL's library, or both, each a series and a history of its own, named after the path, and by the build where one path ran in two; a GEMM run with `-K`, a section per K, and K swept alone at one M x N, one section against K; a band (gbmv, tbsv) sliced against N at one K, its thread scaling and heatmap; a non-default `--trans`, a series of its own, named by it, a file from before the arguments one with the defaults; a series measured other than by default (column-major, cold, padded, other arguments) named so even alone of its backend; names that leave out what a part before them tells apart, and a label naming the version kept out of the history's key (#287); a batch, by its count and mode; the peak, from the results or given to `bmb_report` (twice in single precision), where it came from, a point's percentage of its cores' peak, the roofline's points, roofs and ranges, none without a bandwidth or FLOPs; the peak each level uses (#288) |
| `src/suite` | `test_bmb_suite.sh` | `bmb_suite`: every benchmark of the build tree at tiny sizes through a profile file, a JSON and a log each, then `bmb_report` on the directory; every command of the `quick` and `full` profiles run under `BMB_COUNTS` on the x86 fixture, saying nothing but its counts (#280); `--level`, `--precision`, `--routine` and the shipped profiles through `-n`, a routine's line winning over its level's, the options passed on after the profile's and before `-f json -o`; each refusal before anything runs (no `-o`, a directory holding files or that cannot be made, a bad list, an unknown routine or profile, a profile that cannot be read, a profile line neither a level nor a routine or given twice, `-o`, `-f`, `--peak-gflops` or `--input` passed on or in a profile, a `--blas` path with a newline), `--peak-gbs` passed on; on stand-in trees, an install's layout and a build tree's, a missing routine left out or, asked for, refused, a failure said with its log and the others run (exit 1), a skip; `--blas` (#255): the build tree given twice under two names, a directory and a label each, every result recording the build's backend, then `bmb_report` on both; an install prefix, the directory of its levels and a build tree as suites; a result recording another backend than its suite's `--version`, a failure; a bad or repeated name, a path with no suite, a backend unread, a label passed on, refused; `--blas flexiblas:` (#256), on a stand-in FlexiBLAS: `FLEXIBLAS` set a library, a directory and a label each, beside a `<name>=<suite>`, a library it does not know and a suite not built against it refused; on the build tree, the library loaded now in the `flexiblas` job, refused elsewhere; in the whole-suite run, an extension the library lacks skipped and said, and a routine the library is known to get wrong (`bmb_known_wrong`) failing, alone, with no result |
| `src/mcp` | `test_bmb_mcp.sh` | `bmb_mcp`, through its stdin as a client drives it: the handshake, every tool on the build tree at tiny sizes (the routines, the machine, a benchmark run and read back, one on operands read from files in the results directory, the suite, the report), each refusal before anything runs (a path outside the results directory, an input file's too, more threads than CPUs, a name taken, an argument the tool or the benchmark does not take), a run past the memory limit, one past the time cap, a wrong result, and messages that are not requests; SKIPs without `python3` |
| `tests` | `test_release_files.sh` | `CHANGELOG.md`, `CITATION.cff` and the plugin's manifest agree with the version: an `[Unreleased]` section for a `-dev` one, a dated section for a release, which `CITATION.cff` cites on the same date |
| | `test_editorconfig.sh` | every text file in git follows `.editorconfig`: UTF-8, LF, a final newline, no trailing whitespace, spaces to indent (a tab first in `Makefile.am`); SKIPs outside a git checkout |
| | `test_actions_pinned.sh` | every `uses:` in the workflows is pinned to a full commit SHA, with its version in a comment; SKIPs without `.github/` (the tarball) |
| | `test_configure_paths.sh` | `--with-blas-incpath`/`--with-blas-libpath` come first in the search, ahead of a module's variables and of the directories `configure` probes in a distribution's install (#58): `configure` run per backend, its flags read from `config.log` |
| | `test_coverage_exclusions.sh` | every coverage exclusion in the C code (`GCOVR_EXCL_*`) gives its reason on its line, and every `START` has its `STOP` |
| | `test_spack_repo_index.sh` | each path of `spack-repo-index.yaml`, where Spack looks when the repository is added by its git URL, holds a Spack repository: a `repo.yaml` whose namespace is the directory's name, and `packages/`; SKIPs without the index (the tarball) |
| | `test_plugin.sh` | the Claude Code plugin (`.claude-plugin/`): the marketplace and plugin manifests are JSON with the fields Claude Code reads, the marketplace's one plugin is the repository under the plugin's name, its MCP server is `bmb_mcp`, its skills are there; SKIPs without `.claude-plugin/` (the tarball) or `python3` |
| | `test_routines.sh` | every list of the routines (the levels' and the man pages' `Makefile.am`, the man page's NAME and tables, the README's, the report's `LEVEL` and `FAMILY`, ReFrame's `ROUTINES` and `DIRECTORY`, `bmb_suite`'s, `bmb_mcp`'s) is what `src/c/routines.sh` writes from `src/c/routines.txt`; on a copy, a routine added to the table alone makes the 10 lists it belongs in stale, and a malformed line (a sixth column other than `ext` among them), a duplicate or a missing marker is refused |
| | `test_known_bugs.sh` | every upstream bug `src/c/test_helper.sh` and `bmb_build.c` cite (`OpenMathLib/OpenBLAS#6214`) has its row in `doc/dev/known-bugs.md`, and every row declared is cited there; on a copy, a bug without a row, a row cited nowhere and a row listed twice are each caught, a row "no longer" declared is not required |
| | `test_doc_links.sh` | every relative link in the Markdown files leads to a file in git and, for an `#anchor`, to a heading there, as GitHub spells it; SKIPs outside a git checkout |
| `man` | `test_man_render.sh` | the pages render: placeholders substituted, dated, no groff warning, clean under `mandoc -Tlint`, no command, option or path with a typographic hyphen |
| | `test_man_options.sh` | the pages list exactly the options of `--help`, with the same numeric defaults |
| | `test_man_content.sh` | what the page says against what the programs do: routines and their levels, which dimension is which, the sweep examples, the point limit, the JSON fields (against the keys `bmb_print.c` can write, since a run leaves out those that do not apply — `blas` under Netlib, NVPL and ArmPL), the environment variables, the variables a result records (against `bmb_run_variables`), the exit statuses, the commands in the examples |
| | `test_man_html.sh` | the site `html.sh` builds: every page of its menu there and in every page's menu, every section of blas-microbenchmark(1) on exactly one of its pages, the guides' commands running programs that exist with options they take, every link leading to a file and an anchor of the site or to https, nothing loaded from elsewhere, every section in its page's table of contents, the pages linked to each other, every option of `--help` in the manual's pages, the outputs page showing this version's table, CSV and JSON (and the report's screenshots in a git checkout); `html.sh` fails without mandoc or without the benchmarks |
| | `test_man_install.sh` | after `make install`, `man blas-microbenchmark`, `man bmb_report`, `man bmb_suite`, `man bmb_mcp` and `man bmb_<routine>` open, with this build's install path; `make uninstall` leaves nothing |
| | `test_man_skills.sh` | the skills (`skills/*/SKILL.md`): the front matter of the Agent Skills format, a name that is its directory's and a description; every command in a code block runs a program that exists with options it takes; every `bmb_mcp` tool named is one it lists (not checked without `python3`) |

Some tests SKIP where what they need is missing: `test_bmb_mcp.sh`
without `python3`, the two browser tests
without a browser (see [Testing the
page](doc/dev/report.md#testing-the-page)), the man page tests without
groff or `man`, `test_man_html.sh` without mandoc, `test_editorconfig.sh`
and `test_doc_links.sh` outside a git checkout, `test_actions_pinned.sh`
without `.github/`, `test_spack_repo_index.sh` without the index, `test_configure_paths.sh` in a source tree configured
in place, `test_bmb_alloc_failures.sh` under AddressSanitizer (the
`sanitizers` job) and outside glibc, `test_bmb_colors.sh` without `script(1)` or a terminal it can open, `test_plugin.sh` without `.claude-plugin/` or `python3`, `test_bmb_star.sh` on one core, and the tests of an extension of the BLAS (axpby, gemmt, sbgemm) where the library lacks it, and, under a backend with only some of the routines (Kokkos Kernels, #367), each routine it lacks and the tests of the harness that need one (`bmb_needs`), and, where it runs on one thread (a Kokkos without OpenMP, `BMB_ONE_THREAD`), `test_bmb_report_render.sh`, whose thread scaling needs two, and `test_bmb_threads_env.sh`, whose thread counts do; `test_netlib_cblas` is only built for Netlib, `test_kokkos_cblas` for Kokkos Kernels. Every
other test runs anywhere. The mandoc lint is left out, with a
note in the log, where mandoc is not installed. `BMB_MAN_STRICT=1` turns
each of those into a failure — the `man` CI job sets it.

Three rules the existing tests follow, and new ones should too:

- **Tiny sizes only.** A benchmark test that allocates gigabytes takes the
  machine down with it (one did). Test limits through the parser, which
  refuses before allocating.
- **Generate current-format input; keep only old formats as fixtures.**
  Fixtures of the current format fall out of date silently.
- **Prove the test can fail.** Before relying on a new check, break the code
  it guards (a flipped comparison, a removed line) and watch it fail, then
  restore it. Each test here was checked that way; two of them passed when
  broken the first time, which is how the rules in [Testing the
  page](doc/dev/report.md#testing-the-page) were learnt. Make sure the mutation still
  *compiles* — under `--enable-werror` an unused variable stops the build,
  `make check` then runs the old binary, and the test "passes". Commit
  the change before mutating it: restoring the file with `git checkout`
  takes an uncommitted fix with it, as it took #187's (its new test
  caught it in CI).

## Layout

```
src/c/           # the tests across every benchmark (test_bmb_*.sh), the
                 # helper the per-routine tests share (test_helper.sh),
                 # bmb_failalloc.c, the allocation-failure library,
                 # bmb_kokkos_tool.c, a counting Kokkos Tools library, and
                 # routines.txt, the table of routines, with routines.sh,
                 # which writes every list of them from it
src/c/common/    # bmb_options (CLI parsing), bmb_bench (sweep/timing driver),
                 # bmb_result + bmb_print (txt/csv/json), bmb_threads
                 # (thread-count resolution), bmb_star (--star's instances),
                 # bmb_build (what this build is), bmb_input (--input's
                 # .mtx and .npy reader, and SHA-256),
                 # bmb_machine (what it runs on), bmb_verify (--verify's
                 # references), bmb_prec.h (what a family's precision
                 # changes), bmb_log, bmb_timer; fixtures/machine/, the
                 # fake /proc and /sys trees of test_bmb_machine;
                 # fuzz_bmb_options.c, the parser's fuzz target, and fuzz/,
                 # its seed corpus and dictionary
src/c/netlib/    # the CBLAS shim over Netlib's Fortran BLAS, and its test
src/c/kokkos/    # the CBLAS layer over KokkosBlas (C++), its own kernels forced
                 # (bmb_kokkos_native.hpp, #380), its stubs for
                 # the routines it lacks, and its test
src/c/mkl/       # the cblas.h MKL lacks, over its mkl_cblas.h
src/c/level<N>/  # the sources of the families (bmb_<family>.c, one for
                 # all its precisions, #166) and the level-wide tests; a
                 # directory per precision (single, double, complex,
                 # complex16) with each routine's test, where its program
                 # is built (#148). Which routine is what:
                 # src/c/routines.txt
src/report/      # bmb_report: the script, the HTML template, how the two
                 # are assembled, fixtures in the formats it refuses, and
                 # the browser tests (browser.sh, test_report.js)
src/suite/       # bmb_suite, which runs the suite into one directory of
                 # results, and its test
src/mcp/         # bmb_mcp, the MCP server agents run the benchmarks
                 # through, and its test
skills/          # the skills (SKILL.md, the Agent Skills format) that
                 # tell an agent how to measure, compare and read
                 # results, installed in $(pkgdatadir)/skills
man/             # the man pages, blas-microbenchmark(1), bmb_report(1),
                 # bmb_suite(1) and bmb_mcp(1), html.sh and devpage.sh, which make the
                 # documentation site, site.css, its stylesheet, and
                 # site/, its guides;
                 # the man page tests and man_helper.sh, what they share
doc/             # the report's chart images, which the README and the
                 # site show, and screenshots.sh, which makes them
doc/dev/         # the rest of this guide, one file per part (see above)
tests/           # the project's own tests: the release files, the
                 # editor settings, the documentation's links, the pins,
                 # configure's search order, the coverage exclusions, the
                 # lists of routines, the known bugs, the Spack
                 # index, the plugin
.clusterfuzzlite/
                 # how ClusterFuzzLite builds the fuzz targets (its
                 # Dockerfile, build.sh and project.yaml), for the fuzz
                 # CI job
packaging/spack/ # the Spack package, as a Spack package repository
packaging/docker/
                 # the Dockerfile, and the ignore file of its build context
packaging/reframe/
                 # the ReFrame tests, and how a site runs them; also
                 # distributed, and installed in $(pkgdatadir)/reframe
.github/         # the workflows (ci, fuzz, codeql, scorecard, pages, release),
                 # Codecov's settings (codecov.yml), the issue and pull
                 # request templates, Dependabot's settings, and the
                 # community files GitHub reads there: CODE_OF_CONDUCT.md,
                 # SECURITY.md, and REVIEWS.md beside the PR template
.github/scripts/ # what CI runs: lint.sh (make lint), cppcheck.sh, verify-sweep.sh,
                 # spack-check.sh, install-oneapi-mkl.sh,
                 # install-kokkos-kernels.sh, and the
                 # sanitizers job's leak suppressions (lsan-suppressions.txt)
```

The top of the repository holds only what has to be there: the README,
the LICENSE, CHANGELOG.md, CONTRIBUTING.md, this file (where coding
agents look), CITATION.cff (where GitHub looks), spack-repo-index.yaml
(where Spack looks, in a clone added by its URL), the build files
(`configure.ac`, `Makefile.am`, `autogen.sh`) and the dot files and
directories (`.clusterfuzzlite/` is where ClusterFuzzLite looks,
`.claude-plugin/` where Claude Code looks for a plugin marketplace). A new
file goes in one of the directories above.

`common/` builds into a static convenience library (`libbmbcommon.a`, never
installed); each `level{1,2,3}` routine builds to its own installed
executable named `bmb_<routine>`, in the build tree beside its source
(`build/src/c/level3/double/bmb_dgemm`).

Those go to `$(libexecdir)/blas-microbenchmark/level<N>`, the layout
osu-micro-benchmarks uses, rather than to `bin` — dozens of executables named
`bmb_*` have no business sitting in `$PATH`. Each level's `Makefile.am`
declares it with a custom Automake directory variable:

```make
level1dir = $(pkglibexecdir)/level1
level1_PROGRAMS = double/bmb_dasum ...
```

A program in a subdirectory is installed by its name alone, so the
directory per precision of the source and build trees is not in the
installed one (#148): `level1/bmb_dasum`, as it always was. That
layout is the users' (the README's `PATH`, the man page's FILES, Spack,
the Docker image, the ReFrame tests, their scripts) and does not change
with the sources'.

This is a **deliberate** departure from the GNU standards, which reserve
`libexecdir` for "programs to be run by other programs rather than by
users" and would put these in `bindir`. It was weighed against two
alternatives and kept on purpose, so don't "fix" it:

- *Dozens of binaries flat in `bin`* is what the standards actually call for, and
  what most projects do. It was rejected because the level grouping was
  asked for explicitly.
- *A `bmb` launcher in `bin` running the level binaries from `libexec`*,
  the way `git` uses `libexec/git-core`, would make this layout
  standards-correct. It was rejected as more machinery than the grouping
  is worth. It stays the right answer if the flat `$PATH` ever becomes the
  bigger annoyance.

The cost is that no benchmark lands in `$PATH`; README.md gives the two
lines that put the three directories there. The exceptions are the three
user-facing commands, `bmb_report`, `bmb_suite` and `bmb_mcp`, which go to `$(bindir)`
— and so follow `--prefix`, `--bindir` and `DESTDIR` like anything else
Automake installs. `bmb_suite` runs the whole suite (#254); it is not the
launcher rejected above, and the benchmarks keep their names. CI checks that on every pull request (the `openblas` job's "Install
layout" step: nothing may land outside the prefix), and the release
workflow checks it again from the tarball.

Note it's `level<N>_PROGRAMS`, **not** `check_PROGRAMS` — the latter would
build the benchmarks only under `make check` and install nothing.

## Code style

- `.editorconfig` tells editors the layout: UTF-8, LF line ends, a final
  newline, no trailing whitespace, 4 spaces to indent (2 in HTML, CSS,
  JS, YAML, JSON and Markdown), tabs in `Makefile.am`.
  `test_editorconfig.sh` holds every file in git to it, except the
  width: continuation lines are aligned by hand on what they continue.
  There is no `.clang-format`: the closest configuration still rewrote
  116 lines in 14 files, flattening hand-aligned tables and test
  matrices (issue #15).
- No comments except for non-obvious *why* (a hidden constraint, a numerical
  stability trick, a workaround). Don't restate what the code does.
- Any use of a POSIX function not in strict ISO C (`clock_gettime`,
  `strdup`, ...) needs `#define _POSIX_C_SOURCE 200809L` as the very first
  line of that `.c` file (before any `#include`) — see `bmb_timer.c` /
  `bmb_options.c`. Without it, a strict `-std=c11` build fails.
- Keep `common/` generic: routine-specific logic (shapes, alpha values,
  in-place resets) belongs in the `level{1,2,3}` file, not in `bmb_bench.c`.
- Don't leave an exported function with no callers. `common/` is a
  convenience library for the benchmarks, not a general-purpose one, so an
  unused entry point is dead weight that still has to be read and kept
  compiling.
- The project builds with zero warnings under `-Wall -Wextra`. `configure`
  adds both (after checking the compiler takes them) to `BMB_WARN_CFLAGS`,
  which every `Makefile.am` picks up through `AM_CFLAGS`. They go in
  `AM_CFLAGS` rather than `CFLAGS` so a user-supplied `CFLAGS` still gets
  the last word; `--disable-warnings` turns them off.
- CI adds `--enable-werror` on top, which is what makes that a fact rather
  than an aspiration. It is deliberately *not* the default: a compiler
  newer than a given release will eventually warn about something, and
  that must not stop anyone building it.
- Warnings coming out of a *backend's* headers are the backend's, not
  ours, and must not fail the build: add that directory with `-isystem`
  rather than `-I` (BLIS's `cblas.h` defines static helpers most
  translation units never call, which is two `-Wunused-function` per
  benchmark). Hint directories keep using `-I` and are searched first, so
  a loaded module still wins over a distro probe.
- `configure` also adds `-ffp-contract=off` (`BMB_FP_CFLAGS`, in the same
  `AM_CFLAGS`): GCC and Clang otherwise fuse `a*b + c` into one
  multiply-add where the target has one (aarch64 always, x86 under
  `-march`), and the operands' fill then depended on the build (#340).
  Every library must be given the same bytes. The libraries measured are
  built on their own, so this changes nothing timed; a new `Makefile.am`
  that compiles benchmark code takes it too. Like the warnings, a user's
  `CFLAGS` comes after it, and `-ffp-contract=fast` there (or Clang's
  `-Ofast` and `-ffast-math`, which imply it) turns contraction back on:
  `test_bmb_fill_s` and `test_bmb_fill_d` then fail under `make check`.
