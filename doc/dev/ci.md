# CI

What each CI job is for. Start at [AGENTS.md](../../AGENTS.md).

`ci.yml` gives its jobs a read-only token (`permissions: contents:
read`), except the `coverage` job's OIDC token (`id-token: write`), which
authenticates its upload to Codecov; only `pages.yml`, `release.yml`,
`codeql.yml` and `scorecard.yml` ask for more: the first two for what
they publish, CodeQL to upload its results, Scorecard to sign the
results it publishes. Every action is pinned to a full commit SHA, with its version
in a comment (`actions/checkout@3d3c42e… # v7.0.1`): a tag can be moved to
other code, a commit cannot. `test_actions_pinned.sh` refuses anything
else. Dependabot (`.github/dependabot.yml`) proposes updates of the
actions, grouped, once a week, and updates the SHA and the comment
together; it does the same for the Docker image's base, pinned by digest
([packaging](packaging.md#the-docker-image)), and for the image
ClusterFuzzLite builds in ([fuzzing](#fuzzing)); to pin a new action by hand, take the commit of its latest
release (`gh api repos/OWNER/REPO/commits/vX.Y.Z -q .sha`). `main` is protected: no force push or
deletion, and a pull request needs every required check green to merge:
every job of `ci.yml` except `coverage`, which is there to be read. A
new job goes into the required checks (the branch protection settings)
when it merges, or it can fail without stopping anything.

### Waiting less (#305)

A personal account runs 20 jobs at a time and a pull request starts
about 30,
so with several open, runs queue for an hour. Three things keep that
down:

- **A superseded run is cancelled**: `ci.yml`'s `concurrency` group is
  the pull request's, and a new push cancels the run in progress. A run
  on `main` is never cancelled.
- **A documentation-only pull request builds less**: the `changes` job
  looks at what the pull request changes. When every file is Markdown,
  under `doc/dev` or `doc/images`, a man page or a guide of the site,
  the `openblas` job (whose `make check` reads every page and link) and
  the `man` job run, and the twelve jobs that build and test a library
  otherwise are skipped. A skipped job passes a required check, so they
  run when `changes` fails (`!cancelled()`). The required matrix jobs
  (`browsers`, `docker`, `spack`, `kokkos-kernels`) always run, the
  last skipping its steps instead (#400): a matrix job
  skipped whole reports under its bare name, and its checks, required
  under their matrix names, would never come. `coverage`, a matrix job
  not required, is skipped whole.
- **No run again before a merge**: AGENTS.md's "Working on an issue"
  says when a green pull request needs updating, and when its files'
  tests run locally instead.

GitHub Actions (`.github/workflows/ci.yml`) runs `./autogen.sh`,
`configure --enable-werror`, `make`, and `make check` on every pull
request and push to `main`,
once per implemented backend: `openblas`, `blis`, `aocl` (AOCL-BLAS,
built from AMD's sources), `netlib` and `mkl` on `ubuntu-latest`,
`flexiblas` in a Fedora container, `nvpl` and `armpl` on
`ubuntu-24.04-arm` (GitHub's free
Linux arm64 hosted runner for public repos — both those backends are
aarch64-only). Keep it green — a routine that only works "on my machine"
isn't done.

The `kokkos-kernels` job (#371) builds Kokkos and Kokkos Kernels 5.x
itself, Ubuntu's being too old (Kokkos 3.7, Kokkos Kernels only inside
Trilinos 13.2): `.github/scripts/install-kokkos-kernels.sh` fetches the
release tarballs, checks them against the SHA-256s it pins with the
version, and builds the BLAS component with CMake and Ninja. Its three
legs are three things measured: `native`, OpenMP and no TPL, Kokkos
Kernels' own kernels; `tpl-blas`, OpenMP with its TPL on Ubuntu's
OpenBLAS (#370), which has the LAPACK `crot_` and `zrot_` its complex rot
calls; and `serial`, Serial only, one thread. Each build is cached
(`~/kokkos`), keyed on the variant and the script's hash, so a new
version or option rebuilds it and nothing else does; the `coverage`
job's `kokkos-kernels` leg, the `reframe` job and CodeQL restore the
`native` one, which is
why the job runs on `ubuntu-latest` as they do. Each leg checks that
`configure` found Kokkos Kernels with one thread exactly where Kokkos has
no OpenMP (`BMB_ONE_THREAD`), and that `--version` names the execution
space and the TPL it was built with, then runs `make check` and the
verification sweep, at one thread on `serial`; on `tpl-blas`, the sweep
again with `BMB_KOKKOS_NATIVE=1`, Kokkos Kernels' own kernels forced where
its TPL would take the calls (#380), after checking `configure` found the
dispatch classes it calls. The `coverage` job's `kokkos-kernels` leg runs
`test_bmb_verify.sh` once more the same way, so that the header those
calls are in counts. The job always runs, and
skips its steps on a documentation-only pull request (`BUILD`): a matrix
job skipped as a whole reports one check, `kokkos-kernels`, and never
its legs, which are required (#400).

The `ilp64` job builds against Ubuntu's 64-bit-integer OpenBLAS
(`libopenblas64-pthread-dev`, whose `cblas.h` includes an
`openblas64_config.h` the package lacks, linked in by the job) with
`configure --enable-ilp64` (#172), checks `--version` says 64-bit
integers, runs `make check` and the verification sweep; the `mkl` job
runs `make check` again with ILP64.

The `openblas` job also installs into a staging root and fails if anything
lands outside `--prefix`, or if `bin/bmb_report`, `bin/bmb_suite`,
`bin/bmb_mcp`, the skills, the `libexec` benchmarks and the man pages
(`bmb_mcp.1` among them) are not where the README says, then runs the
installed `bmb_mcp`;
installed for real, `bmb_suite` runs two of the benchmarks there; and it fails
if the browser tests skipped, since the x86 runners have Chrome.

The `blis` job also builds OpenBLAS beside BLIS and runs `bmb_suite
--blas` across the two (#280): each library's results in its own
directory, recording its own backend, and `bmb_report` on both. `make
check` gives `--blas` the same build tree twice.

The comment above each job is published on the site's Development page,
with its runner, configure line and steps: keep it saying why the job
exists.

The `browsers` job builds with OpenBLAS and runs only `src/report`'s tests,
once in Firefox (through geckodriver) and once in Edge, both preinstalled
on the runner image — Edge is installed from Microsoft's repository if it
ever stops being. It exists because Firefox is the browser users are told
to use, and Chrome passing says nothing about it. Its Firefox leg also
runs `doc/screenshots.sh` on a report of tiny runs and requires every
image it takes (#283): the script finds each chart by its title, and a
change to the page that loses one would otherwise go unseen until the
images are next redone.

The `man` job runs the man page tests in a Fedora container: another
groff and man-db build than Ubuntu's, plus mandoc for its lint, with
`BMB_MAN_STRICT=1` so that a missing tool fails instead of skipping. It
builds without `--enable-werror`, since Fedora's newer GCC is not what it
is there to test; Fedora keeps `cblas.h` in `/usr/include/openblas`, which
it finds through `OPENBLAS_INCDIR`, the hint a cluster module would set.
Fedora's OpenBLAS (0.3.34 from Fedora 45 on, with `DYNAMIC_ARCH`) crashes
on a batch of small matrices, so the job also runs
`test_bmb_gemm_batch.sh`: the only one where the benchmarks' refusal of
such a batch runs (#330). Fedora 45 also brought groff 1.24, which the
pages' `.nr HY 0` and `\-` in `.TH` are for, and a `man-db` without `col`
unless `util-linux` is installed. It then runs `make html`, as `pages.yml` does on `main`, where the tests
run `html.sh` alone (#283).

The `spack` job builds the Spack package with Spack, against OpenBLAS,
BLIS, AOCL-BLAS, Netlib, FlexiBLAS and MKL, and as `+kokkos` against
Kokkos Kernels' own kernels on OpenMP (#372), from this commit's tarball and from the
latest release (which `+kokkos` refuses before 1.12.0), and runs its tests (`spack test run`), through
`.github/scripts/spack-check.sh`; see [packaging](packaging.md#in-ci).

The `docker` job builds the Docker image once per backend it offers
(OpenBLAS, BLIS, Netlib, MKL) and runs every benchmark from it, then
what a user of the image relies on: `man`, results in a mounted
directory, the warning under a CPU quota, and, once, hadolint and
Apptainer; see [packaging](packaging.md#in-ci-1).

The `reframe` job runs the ReFrame tests on an install and on this
commit's tarball, with references met and not, and checks their list of
routines against the benchmarks; every test passes, but an extension of
the BLAS the library lacks (#171), which skips; see [packaging](packaging.md#in-ci-2).

The site is published by its own workflow, `pages.yml` (see [The
site](documentation.md#the-site)), not by `ci.yml`.

The eleven jobs that test a library (`openblas`, `blis`, `aocl`, `netlib`,
`nvpl`, `armpl`, `flexiblas`, `mkl`, `kokkos-kernels`, `sanitizers`, `ilp64`) also run `.github/scripts/verify-sweep.sh` ("Verified at
real sizes"): every benchmark, as many as `routines.txt` lists (#281), checked at sizes a user measures — a
few MB per operand — with non-square shapes, 1, 2 and 4 threads and both
storage orders, on
that job's library; then each argument other than its default, one at a
time, over the routines that take it (a transposed GEMM, a lower or
right-side triangle, herk with C), GEMM with a K of its own and batched
in each mode, a mode the library has not being a skip (#277), and so
is an extension of the BLAS it lacks (#171): `openblas` (axpby), `blis`
and `nvpl` (axpby, gemmt), `aocl` (axpby, gemmt under both names),
`armpl` (axpby, gemmt, sbgemm), `kokkos-kernels` (axpby, from its layer)
and `mkl` (all of them, gemmtr's name and the bf16 GEMM's included) check first that `configure`
found those their library has, so that a broken probe cannot skip them
everywhere. `make
check` runs `--verify` on tiny sizes only, and
a tolerance too tight for a real size, or a library that is only wrong
once it splits the work between threads, would get through it. Every
run goes without warm-up (`-w 0`), which a check does not need: about a
minute on OpenBLAS; the sanitizers job runs it under ASan and UBSan too.

## Coverage

The `coverage` job builds at `-O0` with `--coverage`, runs `make check`,
and reports with `gcovr` which lines and branches of the C code the tests
reached, the tests' own files left out (`test_*`, and the fuzz targets'
`fuzz_*`). It does so once per backend Ubuntu packages, OpenBLAS, Netlib
and BLIS, once with oneMKL, the only one with a bf16 GEMM, which
`sbgemm` needs (#355), and once with Kokkos Kernels' own kernels, whose
CBLAS layer is C++ (`CXXFLAGS` with `--coverage`, #371): code that only runs under one of them (a library
with no version string, a single-threaded one, Netlib's CBLAS layer, an
extension the others lack) counts where it runs, and lines inside another backend's `#if` are not compiled,
so not counted (#132). Inline functions from headers that are not the
project's are not instrumented (`-fprofile-exclude-files`): BLIS's
`blis.h` points them, through `#line`, at its own build tree, where
gcovr cannot find them (#349). The per-file summary is on the run's page; the
line-by-line HTML report, an lcov file and a Cobertura one are in the
`coverage-<backend>` artifact. AGENTS.md gives the same commands for a local run.
The Cobertura file goes to [Codecov](https://codecov.io/gh/MathieuCAISSA/blas-microbenchmark),
which draws the README's coverage badge and the history of the figure,
merging the five reports of a commit (each flagged with its backend):
uploaded with the job's OIDC token, so no secret is stored, and without
failing the job when Codecov is down. `.github/codecov.yml` keeps its
statuses informational and its pull request comments off. Codecov's
figure was lower than gcovr's for the same report (87% against 92.5% of
lines, at 1.5.0): it counts a line where only some branches were taken
as partial, not covered. gcov gives every C++ call that may throw an
exception edge, which no test takes: before gcovr was run with
`--exclude-throw-branches` (#421), they made most lines of
`src/c/kokkos` partial, 44.8% for `bmb_kokkos_native.hpp` with every
line run. The C code has none.

The project's answers to the [OpenSSF Best Practices](https://www.bestpractices.dev/projects/15515)
criteria, which the README's badge shows (passing, at 1.5.0), are kept
on bestpractices.dev; each points at the file here that meets it, so a
change that moves one of those files (`CONTRIBUTING.md`,
`.github/SECURITY.md`, `REVIEWS.md`) updates the answers there.

What no coverage job's build takes goes uncounted there: the paths
only another build takes, excluded where they are with their reason
(the ILP64 line, a library that changes gemmt's A or B, an instance
under `--star` failing its setup alone, a 32-bit `size_t`), read at
each release (#326). `sbgemm` was among them from 1.10.0 (#322), when
no coverage job's library had a bf16 GEMM; the `mkl` leg counts it
since 1.11.0 (#355), and checks that `configure` found it.

There is no threshold, on purpose: a number to keep above invites tests
written for the number. The report is for finding paths no test takes.
When it was added (1.3.0-dev) it read 90% of lines, 77% of branches; the
gaps were the out-of-memory paths of every benchmark, the option
parser's error messages, and `bmb_threads.c` at 38%: no test set a
thread-count environment variable (`OPENBLAS_NUM_THREADS`, ...).
`test_bmb_threads_env.sh` (#24) brought it to 100%, and found on the way
that `OMP_NUM_THREADS=-2` labelled a run with 4294967294 threads. The
out-of-memory paths were the rest: `test_bmb_alloc_failures.sh` (#111)
makes each of the 200 or so allocations of the 32 benchmarks fail in
turn, and took lines from 92.5% to 98.3% and branches from 81% to 91%
(Codecov's figure, which counts partly taken branches against a line,
moves with the second).

#131 to #134 took Codecov's figure from 95% to 100%: a coverage job per
backend Ubuntu packages (#132), dead code removed (#133), tests for every
path a test could take (#131, #134, #146), which found three
descriptions cut short. What is left cannot run in the coverage jobs'
builds (OpenBLAS, Netlib, BLIS, oneMKL and Kokkos Kernels, on glibc Linux), and is marked where it
is with gcovr's `GCOVR_EXCL_LINE`, `GCOVR_EXCL_BR_LINE` or
`GCOVR_EXCL_START`/`STOP`, and the reason after a colon, such as:
`uname()` or `clock_gettime(CLOCK_MONOTONIC)` failing, a call shorter
than the clock resolves, `snprintf` returning a negative count, a sweep
of 257 points, which is longer than any may be, glibc's `getopt` leaving
`optind` past `argc`, a branch only FlexiBLAS with Netlib loaded takes
(the `flexiblas` job runs it). An exclusion is for a line no test can
reach in those builds, never for one nobody wrote a test for: the review checks the
reason, and `test_coverage_exclusions.sh` that there is one. Codecov is
sent gcovr's Cobertura report, not its lcov one, which in gcovr 7.0 (the
runners') keeps excluded lines as never run.

## OpenSSF Scorecard

`scorecard.yml` runs [OpenSSF Scorecard](https://scorecard.dev/viewer/?uri=github.com/MathieuCAISSA/blas-microbenchmark)
on every push to `main` and weekly: it scores the project's security
practices (pinned actions, token permissions, branch protection, code
review, signed releases, ...) and publishes the result, which the
README's badge shows. Its job is limited to what publishing allows:
checkout, the Scorecard action, the upload of its SARIF as an artifact.
The SARIF is not uploaded to code scanning, where the CodeQL workflow
fails on any open alert: Scorecard's findings are a score to read, not
defects to dismiss one by one. The `Branch-Protection` check needs a
token that can read the branch protection settings, which the job's own
cannot; without one, Scorecard leaves the check out of the score. It is
left without one on purpose: the higher tiers need pull requests
approved by someone other than their author, which a project with one
maintainer cannot have, so the check would score low and pull the
score down. `Signed-Releases` averages the last five releases: 8 for
the attestation bundle `release.yml` attaches (`<tarball>.sigstore.json`,
#107), 10 for the provenance beside it (`<tarball>.intoto.jsonl`, #127).
1.3.0 to 1.5.0 were attested when built, and their bundle and provenance
were attached afterwards, from `gh attestation download`; 1.2.0 and
older have none. `Packaging` counts the push of the Docker images to
ghcr.io (#108). `Maintained` is 0 for a repository less than 90 days
old, until 2026-12-20 here.

## Static analysis

**`make lint`** (#374) runs the linters the `lint` job runs, the same
script (`.github/scripts/lint.sh`), so that a finding is seen before the
push rather than after it: cppcheck, shellcheck, ruff on the Python (its
rules in `ruff.toml`: pyflakes and pycodestyle's errors, the defects, not
the style), actionlint on the workflows (their `run:` scripts through
shellcheck), hadolint on the Dockerfile, and mandoc's lint of the man
pages. A linter not installed is skipped, saying how to get it; the job
sets `BMB_LINT_STRICT=1`, which makes a missing one fail, and pins the
Python-installed ones (`ruff`, `actionlint-py`, `hadolint-bin`) to a
version. Each was seen to catch a planted finding: an undefined name, an
unknown runner, `RUN cd`, `ls | grep`. Without root, `pip install
cppcheck shellcheck-py ruff actionlint-py hadolint-bin` gives all but
mandoc in a virtual environment; mandoc comes from the distribution. Its
first run found a defect in its own script: a comment line starting with
the word shellcheck, which ShellCheck reads as a directive.

Two analysers read the code rather than run it, so they see the paths no
test takes:

- The `lint` job (the `cppcheck` job before #374) runs `make lint`, whose cppcheck is
  `.github/scripts/cppcheck.sh`, which fails on any
  finding. A wrong finding is suppressed on the line above it with
  `/* cppcheck-suppress <id> */` and a comment saying why;
  `variableScope` (narrowing each variable to its innermost block is a
  style this code does not follow, not a defect) and
  `missingIncludeSystem` are off everywhere, with the
  reason in the script. Its first run found pointer arithmetic on a
  `malloc` result before the NULL check in every `verify()`, undefined
  behaviour on the out-of-memory path, and bare `NULL` as the sentinel of
  a variadic call in the option tests. A family's source
  (`src/c/level<N>/bmb_<family>.c`) is read once per precision
  `src/c/routines.txt` gives it, with that precision's `-DBMB_PREC_<P>`:
  cppcheck, given a `-D`, reads a file in that configuration alone, and
  with no precision `bmb_prec.h` stops at its `#error`, so a run over the
  tree would leave the family unread (#200). To run it locally, after
  configure: `.github/scripts/cppcheck.sh build` (`apt install cppcheck`, or
  `pip install cppcheck`). The same job runs shellcheck over every shell
  script in git, at warning level and above (#283): a finding is fixed,
  or disabled on the line with the reason (`# shellcheck disable=SC2086 #
  ...`); a file that is sourced says its shell (`# shellcheck shell=sh`).
  Locally: `git ls-files -z '*.sh' | xargs -0 shellcheck -S warning`
  (`apt install shellcheck`, or `pip install shellcheck-py`).
- CodeQL (`codeql.yml`, its own workflow) builds the code on OpenBLAS,
  then `src/c/kokkos` alone on Kokkos Kernels, for its C++ layer (#371),
  from the `kokkos-kernels` job's cached build. Not the whole tree again:
  sources compiled twice with other macros put two copies of each
  function in the database, one without callers, which CodeQL reported
  as unused (#393). It runs
  GitHub's security and quality queries, which follow data across
  functions. It runs on every pull request and push to `main`, and
  weekly, since the queries change on their own. Its findings go to the
  Security tab (code scanning), where each is fixed, or dismissed with a
  reason; a pull request's `CodeQL` check fails on a new one in its
  diff, and the run on `main` fails while any is open (below).

  **A pull request's analysis only reports on the lines it changes**
  (its `CodeQL` check fails on a new alert there); the full picture is
  the analysis of `main`. #12's pull request showed no result while
  `main` had four. So outside pull requests (on `main`, weekly, by
  hand), the workflow's last step fails while an alert is open on the
  branch it analysed, and lists them. To list them yourself:

  ```bash
  gh api 'repos/MathieuCAISSA/blas-microbenchmark/code-scanning/alerts?state=open' \
    -q '.[] | "\(.number) \(.rule.id) \(.most_recent_instance.location.path):\(.most_recent_instance.location.start_line)"'
  ```

  Dismissed so far, each with its reason in the alert: the path
  injections from the `BMB_MACHINE_ROOT` test hook (used in tests: it
  reads, for the user running it, files that user can read already), and
  the same for the seed files `fuzz_bmb_options` replays; the
  `-o` file created under the user's umask (won't fix); the exact
  comparison of exactly representable values in `test_bmb_verify.c`;
  `bmb_kk::gemm`'s `alpha == 0`, BLAS's rule that A and B are then not
  referenced, as `KokkosBlas::gemm` tests it (#380);
  the length of `bmb_options_parse()` without comments (the code style
  is comments for *why* only).

## Sanitizers

The `sanitizers` job rebuilds at `-O1` under ASan and UBSan. It is
not a duplicate of the `openblas` job: it sees what a plain build cannot
(out-of-bounds accesses, signed overflow), and the different optimisation
level moves GCC's diagnostics around — the first `-Werror` failure it ever
produced was a format-truncation warning invisible at `-O2`.

Leak detection is on, with the BLAS library's own per-thread buffers --
which it never frees by design -- suppressed by module in
`.github/scripts/lsan-suppressions.txt`. That keeps it useful for our code: an
option string that an early return forgot to free is exactly the kind of
thing it catches. To reproduce locally:

```bash
../configure --enable-werror CFLAGS="-O1 -g -fsanitize=address,undefined" \
    LDFLAGS="-fsanitize=address,undefined"
ASAN_OPTIONS=detect_leaks=1 \
  LSAN_OPTIONS=suppressions=$PWD/../.github/scripts/lsan-suppressions.txt make check
```

## Fuzzing

The `fuzz` job has a workflow of its own, `fuzz.yml`:
[ClusterFuzzLite](https://google.github.io/clusterfuzzlite/)
builds the fuzz targets with clang and libFuzzer in OSS-Fuzz's builder
image (`.clusterfuzzlite/Dockerfile`, pinned by digest, which Dependabot
moves; `build.sh`), then fuzzes each, once under ASan and once under
UBSan: five minutes on a pull request, when the change reaches the
target's code (`code-change` mode), its two jobs required checks; then
from the seeds (`batch` mode) ten minutes after each merge to `main`,
and thirty each week (#276), so that the parser as merged is fuzzed
past a pull request's five minutes. There is one target, `fuzz_bmb_options`
(`src/c/common`): the command-line parser, where everything a user types
arrives. Each input is an argv, split on its NUL bytes; whatever the
parser accepts is held to what the benchmarks rely on (the checks are
in the target), so a wrong answer fails as surely as a crash. Its seed
corpus (`fuzz/bmb_options/`) is the man page's examples and the edges the
unit tests name, its dictionary the options and separators.

A failure in the job names the input that caused it, in the job's
artifacts: add it to the corpus with the fix, so `make check`, which
replays the corpus through the same function in every job, keeps it
fixed. To replay one input locally: `src/c/common/fuzz_bmb_options FILE`
from a build directory, ideally a sanitizer build (above).

ClusterFuzzLite keeps no corpus between runs here: that needs a
repository to keep it in and a token in this one's secrets that writes
to it, a cost not taken (#276). Each run starts from the seeds, which a
crash found on `main` joins with its fix, as on a pull request. OpenSSF Scorecard's
`Fuzzing` check looks for `.clusterfuzzlite/`.
