# Changelog

What changed in each release, for the people who use it. The full notes,
with examples, are on the
[releases page](https://github.com/MathieuCAISSA/blas-microbenchmark/releases).
Versions follow [semantic versioning](https://semver.org/): results from
releases with the same major version can be compared and read by the same
`bmb_report`.

## [Unreleased]

## [1.12.1] - 2026-12-11

### Changed
- The tests check more (#421, #423, #425):
  - GEMM with one column of B and C, column-major too, on every library;
  - a matrix too large for `size_t` refused whichever of A, B and C it
    is: zgemm's C, zgemmt's B with `--ld-pad`, a batch's B and C;
  - `BMB_COUNTS` empty or `0`, measured as without it, and with
    `--batch-mode`;
  - `--star` on one core;
  - `--input`'s messages;
  - Kokkos Kernels' layer: a K of 0, one column column-major, no
    element, `BMB_KOKKOS_NATIVE` empty.
- The coverage report leaves out C++'s exception edges, which counted
  every line of `src/c/kokkos` that calls Kokkos as partly untested
  (#421). Every branch left in the project is tested, or excluded where
  it is with the reason no test can reach it: Codecov reads 100%.

## [1.12.0] - 2026-12-10

### Added
- Kokkos Kernels on the CPU as a backend (#367),
  `--with-blas-backend=kokkos-kernels`. Its BLAS, `KokkosBlas`, runs
  through OpenMP, with the threads `-t` gives, or Serial, on one; Kokkos Kernels
  and Kokkos 5.x, found through `KokkosKernels_ROOT` and `Kokkos_ROOT`.
  The benchmarks call it through a CBLAS layer of their own, and the
  routines it does not give skip (exit 77). At level 1 (#368): asum,
  axpy, axpby, nrm2, scal and swap in every precision, sdot, ddot, cdotc,
  zdotc, isamax, idamax, srot and drot; not copy, dotu, icamax or izamax,
  which KokkosBlas does not have in BLAS's meaning. At levels 2 and 3
  (#369): gemv, gemm, trmm and trsm in every precision, ger, geru, gerc,
  syr, her, syr2 and her2, in either storage order, row-major given to
  KokkosBlas as row-major. Its trmm ignores `--diag U`
  (kokkos/kokkos-kernels#3432, reported from here), which `--verify`
  stops on; so does its gemm of one column of B and C, row-major and
  padded (`-M 1 --ld-pad`), which it takes as contiguous
  (kokkos/kokkos-kernels#3442, reported from here, #413).
  `--version` and every result give both versions, the execution space,
  and the library it hands its calls to, if any. `KOKKOS_NUM_THREADS` is
  recorded with the other thread variables; a Kokkos without OpenMP
  reads neither it nor `OMP_NUM_THREADS`, and runs on one thread. A TPL's
  library is told the count `-t` gives (OpenBLAS, MKL, BLIS, an OpenMP
  one), and a profiler loaded with `KOKKOS_TOOLS_LIBS` sees every call
  (#415).
  Every result says which path its calls took (#370): `# path: native`,
  Kokkos Kernels' own kernels, or `via OpenBLAS 0.3.26`, the library its
  TPL hands them to; watched on a call outside the timing, as a TPL hands
  some calls back (axpby; syr, syr2, her, her2 and gerc with a row-major
  matrix). A run that makes no such call (`-C -x 0 -w 0 -b 1`) records
  none. `bmb_report` keeps the paths apart, as series and as histories,
  named after them, and `bmb_mcp`'s `run_benchmark`, `read_result` and
  `run_suite` give each result's path (#392).

- `BMB_KOKKOS_NATIVE=1` runs Kokkos Kernels' own kernels in a build with
  a TPL (#380), so that one build measures both paths, the result
  recording the variable and `# path: native`; through Kokkos Kernels'
  internal dispatch classes, which `configure` checks, the variable
  refused where they are of another shape, and any value but 1, 0 or
  empty (#415), before anything is printed.
- Spack: `blas-microbenchmark +kokkos` builds the benchmarks against
  Kokkos Kernels 5.x (#372), its own kernels or its TPL as Kokkos
  Kernels' spec says (`^kokkos-kernels +openmp +blas`); ReFrame's
  `blas_backend=kokkos-kernels` builds against one a site provides.
- A guide to Kokkos Kernels on the site (#381): what is measured, its
  own kernels or the BLAS its TPL hands the calls to, how to build each,
  and how to compare them with the library alone.

### Changed
- Bugs are reported to mathieu.caissa@asplus.fr (#377), the address
  `configure --help` gives.

## [1.11.0] - 2026-12-06

### Added
- `--fill` chooses the operands' values (#335): `pattern`, the fixed
  values every result had until now and the default; `random`, uniform
  values of the same range from a fixed seed; `subnormal`, the pattern
  scaled so that the products the routine computes are subnormal, which
  many processors compute far more slowly (dgemm at 500 went from 29.7
  GFLOP/s to 0.21 on OpenBLAS); `zero`, on which a library may skip work.
  `--verify` checks every fill, with the slack subnormal rounding needs,
  and still catches a library that flushes subnormals to zero, sbgemm
  apart: its bfloat16 units may flush them, and under `subnormal` its
  check allows that, catching only a result of normal size (#352).
  sbgemm, whose operands were always the pattern, takes the fill too.
  Every output records the fill (JSON `run.fill`), `bmb_report` keeps
  each a series of its own, and `bmb_mcp`'s `run_benchmark` and
  `run_suite` take it.
- `--input NAME=FILE[,FILE...]` reads an operand from a file (#336), to
  check a library on one's own matrices with `--verify`: Matrix Market's
  dense format (`.mtx`, `array`: real, integer or complex; general,
  symmetric, skew-symmetric or Hermitian) or NumPy's (`.npy`: float32,
  float64, complex64, complex128, little-endian, C or Fortran order).
  Every routine
  takes the operands it reads (A, B, x, y) as it is passed them, a
  transposed A stored K x M; a band or packed matrix is given whole, a
  band's K read from it. The sizes are the files', checked against each
  other and the routine before anything runs, with every value; several
  files, separated by commas, are several points, one a set, 256 at
  most. Refused with it: `-v`, `-m`, `-M`, `-K`, a `--batch-count` above
  1, and a set that would take more than half the memory. Every output
  records each file with its sizes, type and SHA-256 (the text and CSV
  outputs' `# input set` lines, JSON's `run.inputs`), and each point its
  set (a `set` column in the text and CSV outputs, `set` in JSON's
  results); `bmb_report` keeps the series of other files apart;
  `bmb_mcp`'s `run_benchmark` takes `inputs` from inside its results
  directory, and `bmb_suite` refuses the option, which belongs to one
  routine.

### Changed
- The text and CSV outputs' operands line names the fill first:
  `# operands: pattern fill, aligned to 64 bytes, ...` (#335).

## [1.10.1] - 2026-11-05

### Added
- The documentation says what a fair comparison rests on and how to make
  one (#337): every library gets the same operands, filled by the
  benchmarks themselves (`blas-microbenchmark(1)`, "The operands"); one
  library can be given to `bmb_suite` several times, a version or a build
  each (`bmb_suite(1)`, "One library, several builds"); and a matrix's
  structure is its routine's, sparse matrices not being in the dense BLAS
  these libraries implement (the guide "What BLAS is", "Matrix
  structures").

### Fixed
- The operands' values depended on how blas-microbenchmark was built
  (#340): with a target that has fused multiply-adds (`-march`, the
  target flags Spack passes), GCC and Clang fused the fill's multiply and
  add, which rounds once instead of twice, so two builds did not give the
  libraries the same bytes (an exact 0 became 1e-17). `configure` now
  builds the benchmarks with `-ffp-contract=off`; the libraries they
  measure are built on their own, so nothing timed changes.

## [1.10.0] - 2026-11-03

### Added
- Two extensions of the BLAS (#171): `axpby` (y = alpha x + beta y) and
  `gemmt` (one triangle of a GEMM), in the four precisions, checked by
  `--verify` (gemmt's in O(N K), its triangle projected through suffix
  sums), which calls `cblas_?gemmtr` where the library has it (MKL
  deprecates `cblas_?gemmt` for it). `configure` finds them in the
  library's CBLAS (`HAVE_CBLAS_AXPBY`, `HAVE_CBLAS_GEMMT`); where it does not, their
  programs are installed all the same, and measure nothing: exit 77,
  saying which call is missing. `routines.txt` marks them `ext`.
  gemmt's check also requires A and B unchanged: OpenBLAS before 0.3.30
  conjugated one in place (OpenMathLib/OpenBLAS#5143), and before 0.3.29
  filled the other triangle row-major (#4905); `--verify` stops on both.
- `sbgemm` (#322): a GEMM of bfloat16 A and B into a float C, accumulated
  in float, through OpenBLAS's `cblas_sbgemm` (built with
  `BUILD_BFLOAT16`) and ArmPL's, or MKL's `cblas_gemm_bf16bf16f32`,
  skipped where the library has none. `--verify` checks it against the bfloat16 values
  it was given, with single precision's tolerance for K additions. Every
  result records the types (`# types: bf16 inputs, fp32 accumulation and
  output`, `"types"` in the JSON); `bmb_report` judges it by the peak its
  results were given, not by its own, which is double precision's.
- The ReFrame tests skip an extension of the BLAS the library lacks, its
  message as the reason, after the run (#171).
- `bmb_mcp` (#262), installed beside `bmb_report` and `bmb_suite`: an MCP
  server, so that an AI agent lists the routines, describes the machine,
  runs a benchmark or the suite, reads a result and makes the report,
  through tools whose arguments are fields. Every run is checked before
  it starts (its arguments, its operands against the memory, its threads
  against the CPUs, every path inside the results directory) and
  stopped at a time cap. Python 3, standard library only; `bmb_mcp(1)`.
- Skills (#263), installed in `$(pkgdatadir)/skills`: `blas-benchmark`,
  `blas-compare` and `blas-results`, in the Agent Skills format, which
  tell an agent how to measure a routine, compare libraries and read the
  results as this project does, with `bmb_mcp`'s tools or the commands.
  A guide on the site, "With an AI agent".
- A Claude Code plugin (#264): the repository is a plugin marketplace
  whose plugin brings `bmb_mcp` and the skills, `/plugin install
  blas-microbenchmark --marketplace MathieuCAISSA/blas-microbenchmark`.
  The Docker image has `python3` and runs `bmb_mcp` (`docker run -i`); the
  Spack package depends on Python at run time and tests the server.
- `configure --enable-ilp64` (#172): the library's 64-bit integer
  interface, OpenBLAS's (Debian's `libopenblas64`, or a build with
  `INTERFACE64=1`) or MKL's; any other backend is refused. A vector may
  then hold more than 2^31 elements. `--version` (`Integers:`) and every
  result (`# integers: 64-bit (ILP64)`, `"blas_int_bits"` in the JSON,
  which every build now writes) say the width.
- `--star` (#173): `-t`'s counts as instances of one thread, each a
  process pinned to a core of its own (the first CPU of each core in the
  affinity), all measured at once, as HPC Challenge's "star" mode: how a
  machine shares its memory bandwidth, or what its cores reach together,
  under one job per core. A sample is the slowest instance's time; the
  rates are the instances' sum. Without `-t`, one instance a core; more
  instances than cores is refused. The text has a `# star:` line, the
  JSON's run block `star` with the CPUs, and `bmb_report` draws such a
  run as a series of its own.
- A guide on the site, "What BLAS is" (#314): the interface and its
  libraries, the three levels and what limits each, the four precisions,
  and what each family of routines computes.

### Known issues
- OpenBLAS's `--batch-mode strided` call computes wrong: column-major
  calls are refused from 0.3.31 to 0.3.34 (OpenMathLib/OpenBLAS#5979,
  fixed for 0.3.35), and the complex ones are wrong from two matrices on
  from 0.3.31 to 0.3.34 (OpenMathLib/OpenBLAS#6214, reported from here,
  fixed for 0.3.35). `--verify` stops on both, exit 2.
- OpenBLAS's gemmt before 0.3.30 conjugates an operand in place
  (OpenMathLib/OpenBLAS#5143), and before 0.3.29 fills the other
  triangle row-major (OpenMathLib/OpenBLAS#4905): `--verify` stops on
  both.

### Fixed
- A batched GEMM of small matrices (M x N x K up to 100^3) crashed with
  OpenBLAS 0.3.28 to 0.3.34 built with `DYNAMIC_ARCH`, as distributions
  build it (Fedora 45's, Debian trixie's): the group call from 0.3.28
  (OpenMathLib/OpenBLAS#5980), the strided one from 0.3.31 (#6086),
  both fixed in 0.3.35 (#330). The benchmark now refuses a run with
  one such point before the call, saying why: exit 77, nothing
  measured. A run whose points are all larger, and `--batch-mode loop`,
  are measured.
- The man pages under groff 1.24 (#330): hyphenation, turned off, came
  back after one paragraph, and the header's hyphens were typographic
  ones.
- `bmb_report`'s roofline labelled a log tick below 0.01 with two
  decimals, 0.005 as "0.01" (#290): such a tick now keeps its one
  significant figure.

## [1.9.0] - 2026-10-29

### Added
- `bmb_report`: each summary tile links to its routine's section, and a
  list of the routines by level comes before the sections (#289), for a
  `bmb_suite` page of a hundred of them.
- `--peak-gflops` and `--peak-gbs` (#249): a core's peak FLOP rate in
  the routine's precision, and the machine's memory bandwidth, as the
  user knows them, recorded in every output (`# peak:`,
  `peak_gflops_per_core` and `peak_gbs` in the JSON) for `bmb_report` to
  judge the rates by. Never estimated.
- `bmb_report` judges the rates by the peak (#251), the results' or one
  given to it with `--peak-gflops` (a core's, in double precision, twice
  it in single) and `--peak-gbs`: level 3's performance chart gets a line
  at the peak of the thread count's cores and each point its percentage
  of it, levels 1 and 2 a roofline a routine, those with no FLOPs a line
  at the bandwidth (#288), and each routine says the peak it uses and
  where it came from.
- `bmb_report <dir>` (#253): a directory stands for every result under
  it, at any depth, in name order.
- `bmb_suite` (#254), installed beside `bmb_report`: every benchmark, or
  those of some levels, precisions or routines, at each level's default
  size or a profile's (`quick`, `full` or a file), with the options
  after `--` passed on, into one directory for `bmb_report <dir>`. A
  benchmark that fails is said with its log, and the others still run.
  `man bmb_suite`.
- `bmb_suite --blas <name>=<suite>` (#255), once a library: the
  blas-microbenchmark built for each, an install prefix or a build tree,
  into `<dir>/<name>/`, each benchmark labelled with its name, each
  result checked to record the backend its suite was built for. A name
  with the version in it (`openblas-0.3.26`) still makes a history in
  `bmb_report`, and a series is named by it rather than also by its
  version (#287).
- `bmb_suite --blas flexiblas:<name>,...` (#256): one build against
  FlexiBLAS, run once a library with `FLEXIBLAS` set to its name, into
  `<dir>/<name>/`; a name FlexiBLAS does not know refused before
  anything runs.
- Level 1 in every precision BLAS has (#226): `sasum`, `scasum`,
  `dzasum`, `caxpy`, `zaxpy`, `scopy`, `ccopy`, `zcopy`, `cdotc`,
  `snrm2`, `scnrm2`, `dznrm2`, `sscal`, `cscal`, `zscal`, `sswap`,
  `cswap` and `zswap`, 18 more benchmarks, with the options, counts and
  `--verify` of their double-precision counterparts.
- Level 2 in every precision BLAS has (#228): `cgemv`, `zgemv`, `sger`,
  `ssymv`, `ssyr`, `ssyr2`, `strmv`, `ctrmv`, `ztrmv`, `strsv`, `ctrsv`
  and `ztrsv`, 12 more. Under Netlib, a complex one row-major with
  `--trans C` conjugates its vectors around the call, as reference CBLAS
  does, but in place: nothing is allocated in the timed call.
- Level 3 in every precision BLAS has (#230): `ssymm`, `csymm`, `zsymm`,
  `chemm`, `csyrk`, `zsyrk`, `cherk`, `ssyr2k`, `csyr2k`, `zsyr2k`,
  `strmm`, `ctrmm`, `ztrmm` and `ctrsm`, 14 more: every operation the
  suite measures now comes in each precision BLAS defines it in, 76
  benchmarks.
- `isamax`, `idamax`, `icamax`, `izamax` and `srot`, `drot` (#234): the
  index of the largest element, GB/s only, and the plane rotation, 6N
  FLOPs. 82 benchmarks.
- `cdotu`, `zdotu`, `cgeru`, `zgeru`, `cgerc` and `zgerc` (#236): the
  unconjugated complex dot product and the complex rank-1 updates, with
  the counts and `--verify` of `cdotc` and `dger`. 88 benchmarks.
- `chemv`, `zhemv`, `cher`, `zher`, `cher2` and `zher2` (#238): the
  Hermitian level 2 routines, with `--uplo` as their real counterparts.
  94 benchmarks.
- `cher2k` and `zher2k` (#242): the Hermitian rank-2k update, with
  `--uplo` and `--trans` (`N` or `C`) as `cherk` and `zherk`. 96
  benchmarks: every routine of #169's first three steps.
- Packed storage (#244): `sspmv`, `dspmv`, `stpsv` and `dtpsv`, symv and
  trsv on one triangle kept in N(N+1)/2 elements, with no leading
  dimension: `--ld-pad` is ignored for them, with a warning, and their
  results record no padding. 100 benchmarks.
- Band storage (#246): `sgbmv`, `dgbmv`, `stbsv` and `dtbsv`, gemv and
  trsv on a band of K diagonals each side of the main one (gbmv,
  measured square) or off it (tbsv): `-m` is N and `-M` is K. Without
  `-M`, K is N and the band covers the whole matrix; the rates count the
  band's elements inside it. 104 benchmarks. `bmb_report` charts them
  against N at one K, the others in the heatmap (#286).
- Batched GEMM (#159): `--batch-count` matrices per call, passed as
  `--batch-mode` says: `loop`, a call per matrix, every library's
  baseline; `group`, one `cblas_?gemm_batch` call (MKL, BLIS, AOCL-BLAS,
  NVPL, OpenBLAS from 0.3.28); `strided`, one `cblas_?gemm_batch_strided`
  call (MKL, NVPL, OpenBLAS from 0.3.31). `configure` finds which the
  library has; a mode it has not exits 77, measuring nothing. The counts
  are the batch's, `--verify` checks every matrix, the outputs record the
  count and the mode, and `bmb_report` keeps batches apart.
- `-K` (`--matrix-dim3`): GEMM's K apart from M, a sweep like `-m` and
  `-M` (#215), for the shapes K = M cannot give: HPL's updates, a large M
  and N with a small K, or tall and skinny products. Without it, K is M
  and the outputs are as before; with it, every output has a third
  dimension, K (`dim3` and `dim3_label` in the JSON), and `bmb_report`
  draws a section per K, or one charted against K for a sweep of K alone
  at one M x N (#284). Other routines ignore it, with a warning.
- `--trans`, `--uplo`, `--side`, `--diag`: the routine's arguments, one
  value per run, as `--layout` (#221). GEMM takes `--trans` (two letters,
  A's then B's: `NT`, `TN`, ...; C for a complex operand) and GEMV and
  GBMV one, as do the triangular routines and the rank-k updates; `--uplo` the
  triangular, symmetric and Hermitian ones; `--side` symm, hemm, trmm and
  trsm, whose counts follow it; `--diag` the triangular ones (#222).
  `--verify` checks every variant. A routine without
  the argument, or a letter it does not take, is refused with a message.
  Every output records the arguments the routine takes, defaults
  included (`# arguments:`, `arguments` in the JSON's run block), and
  `bmb_report` keeps variants apart. The defaults are what every routine
  measured before.

### Fixed
- `--verify` in single precision did not see a library that skipped the
  call, or got its update slightly wrong, for `caxpy`, `sscal`, `cscal`,
  `sger`, `ssyr`, `ssyr2`, `cgeru`, `cgerc`, `cher` and `cher2` (#239):
  their alpha is kept small so that repeated calls do not drift, and the
  update fell inside the tolerance. Their check now calls with an alpha
  of order 1; the timed calls keep theirs.
- `bmb_report` named a series measured column-major, cold or padded so
  only beside another series of the same backend (#285): a BLIS series
  measured cold beside an OpenBLAS one measured hot was drawn as a
  comparison of the two libraries, without a word. Such a series is now
  always named by how it was measured, and so is one run with arguments
  other than the defaults.
- `bmb_report -- -d.json` (#282): a result file whose name starts with
  `-`, given after `--`, was taken by `sed` for an option, and no page
  was written.

## [1.8.0] - 2026-10-23

### Changed
- The default size depends on the level (#165): 10000000 at level 1 and
  5000 at level 2, past most last-level caches, so that their GB/s are
  the memory's; 2000 at level 3, under a second a dgemm call on one core
  (5 s a point, where 4096 took about 30 s). None is a power of two. A
  run that gave no size measures something else than in 1.7.0; the
  ReFrame tests' defaults are the same.
- Each thread count of a run starts with 0.2 s of warm-up calls
  (`-w`, `--warmup-time`; `-w 0` turns it off), so that a small point
  is not measured before the CPU has left its idle clock (#164).
- Operands are aligned to 64 bytes, where they were wherever `malloc`
  put them (16 bytes with glibc). A library sensitive to it can measure
  differently from 1.7.0 at the same size; `-a 16` comes close to before.

### Added
- Every result says which kernels the library's dispatch chose at run
  time (#162): OpenBLAS's core, BLIS's and AOCL-BLAS's configuration,
  MKL's code branch, `AUTO` where it names none, as on AMD CPUs
  (`# kernels:` in the text and CSV, `kernels` in the JSON, `Kernels:`
  in `-V`), and `bmb_report` shows it beside the library. Netlib, NVPL,
  ArmPL and FlexiBLAS do not say.
- `-T` (`--min-time`) takes samples past `-i` until they add up to a
  time, and `-e` (`--max-spread`) until their interquartile range is
  within a percentage of their median, capped by `-E` (`--max-time`,
  10 s by default) and 100000 samples (#164). The spread is the IQR, not
  the coefficient of variation, which one preempted sample keeps from
  settling. Every row says how many samples it took (`samples`, in the
  CSV and JSON, and in the table with `-T` or `-e`).
- `-a` (`--align`) and `-p` (`--ld-pad`): every operand is aligned, to 64
  bytes by default, and a matrix's leading dimension can be padded, to
  step a power-of-two size such as 4096 off the cache sets
  it would otherwise share (#163). The results say both (`# operands:`,
  `align` and `ld_pad` in the JSON), and `bmb_report` keeps a padded
  series apart.
- `-k cold` (`--cache cold`): each timed call finds its operands out of
  the caches, by rotating over enough copies of them that the others
  reach past twice the last-level cache (#160). The GB/s of a vector that
  fits in a cache then compare with STREAM's, not with that cache's.
  Hot, the default, is what the benchmarks always did. The results say
  which (`cache` in the JSON's run block), how many copies each point
  took (`copies`), and `bmb_report` keeps hot and cold series apart.
- Every result says how it was measured, so that it can be measured
  again (#161): the CPUs the process could run on, the command line, the
  warm-up calls, samples and batch size, the compiler and CFLAGS of the
  benchmarks, and the variables set among those that change what a BLAS
  library does (`OMP_PROC_BIND`, `OMP_PLACES`, `OPENBLAS_CORETYPE`,
  `MKL_ENABLE_INSTRUCTIONS`, ...). Comment lines in the table and the
  CSV, a `run` object in the JSON.
- The median and the quartiles of the samples, in every output, with or
  without `-s`: `median_s`, `q1_s` and `q3_s` in the CSV and JSON, the
  median and the interquartile range in % of it in the table. The
  batch size (`calls_per_sample`) is always in the CSV and JSON too.
  They come after `-s`'s columns, which stay where they were, so a CSV
  read by column position keeps its columns.
- `bmb_report` shows how each series was run (a Run column, the command
  lines in its tooltip), and draws each point's band from the fastest
  sample to the third quartile; the raw data has the quartiles.

## [1.7.0] - 2026-10-19

### Changed
- A build's benchmarks are in a directory per precision of their level,
  `single`, `double`, `complex` or `complex16`:
  `build/src/c/level3/double/bmb_dgemm`. A script that ran them from a
  build tree needs the new path. Installed, nothing moves
  (`<prefix>/libexec/blas-microbenchmark/level3/bmb_dgemm`). The sources
  are arranged the same way.

## [1.6.1] - 2026-10-19

### Added
- Each release carries its provenance as an in-toto file too,
  `<tarball>.intoto.jsonl`: the signed SLSA provenance of the
  `.sigstore.json` bundle, on its own. 1.3.0, 1.4.0 and 1.5.0, which
  were attested when they were built, now carry both, so `cosign` checks
  them as the README says; 1.6.0 carries its provenance too.

### Fixed
- A machine whose CPUs use more frequency governors than the result's
  field holds records those that fit, each whole: the last one was cut
  mid-name, in the text, CSV and JSON results alike.

## [1.6.0] - 2026-10-16

### Added
- The Docker image is published with each release, on
  `ghcr.io/mathieucaissa/blas-microbenchmark`, for x86_64, against
  OpenBLAS (`<version>`, `latest`, `<version>-openblas`), BLIS
  (`<version>-blis`) and Netlib (`<version>-netlib`), with an attestation
  of where it was built; see the README.
- Each release carries the attestation of where its tarball was built as
  a file, `<tarball>.sigstore.json`, which `cosign` checks without the
  GitHub CLI; see the README.
- The ReFrame tests are installed with the benchmarks, in
  `<prefix>/share/blas-microbenchmark/reframe`, and run that install with
  no option: `reframe -c <prefix>/share/blas-microbenchmark/reframe/blas_microbenchmark.py -n bmb_run -r`.
  The README has a section on them, and the man page lists them under
  FILES and EXAMPLES.
- Guides on the documentation site
  (<https://mathieucaissa.github.io/blas-microbenchmark/>): installing,
  a first run, comparing libraries, the BLAS libraries one by one, on an
  HPC cluster, and the ReFrame tests.

### Changed
- The documentation site is reorganised around a menu: Getting started,
  the guides, then the manual, a page per part (options, measuring,
  checking, threads, counters, output, environment, examples), each with
  its table of contents and its previous and next pages. It reads on a
  phone too.
- The man pages, `blas-microbenchmark(1)` and `bmb_report(1)`, give the
  site's address under SEE ALSO.

## [1.5.0] - 2026-10-15

### Added
- Six more benchmarks in single precision and complex: `bmb_strsm`,
  `bmb_ztrsm`, `bmb_ssyrk`, and the complex-only `bmb_zdotc`, `bmb_zherk`
  and `bmb_zhemm` (32 in all). A complex routine counts four times its
  real counterpart's operations; each is checked like the others, the
  Hermitian ones against a reference that, like BLAS, reads only the
  upper triangle and the real part of the diagonal.
- An Intel MKL backend (`--with-blas-backend=mkl`): oneAPI MKL from
  Intel's repository or a module (`MKLROOT`), or Debian and Ubuntu's
  `libmkl-dev`. `-t` sets MKL's BLAS thread count, above
  `MKL_DOMAIN_NUM_THREADS`; without it, `MKL_NUM_THREADS` then
  `OMP_NUM_THREADS`. The Spack package takes `^intel-oneapi-mkl`.
- An AMD AOCL-BLAS backend (`--with-blas-backend=aocl`): AMD's fork of
  BLIS, from AOCL or a module (`AOCL_ROOT`), linked through its threaded
  `libblis-mt`; its results say `aocl` and AOCL-BLAS's version. The
  Spack package takes `^amdblis`.
- A Spack package: `spack repo add` this repository's URL, then
  `spack install blas-microbenchmark ^openblas` (or `^blis`, `^amdblis`,
  `^netlib-lapack`, `^flexiblas`, `^nvpl-blas`, `^armpl-gcc`); `spack test
  run` checks the install, and `spack load` puts the benchmarks on `PATH`.
- A Dockerfile (`packaging/docker`): an image built from the source tree
  against OpenBLAS, BLIS, Netlib or MKL (`--build-arg BLAS_BACKEND=`),
  with the benchmarks on its `PATH`, the man pages and `bmb_report`,
  which Apptainer can convert; see the README.
- ReFrame tests (`packaging/reframe`): one per routine, on an installed
  copy or one built from a release tarball, verified, with their rates
  as performance variables and a site's references read from a JSON
  file; see `packaging/reframe/README.md`.
- A warning when `-t` asks for more threads than the CPUs the process may
  run on: its CPU affinity (`taskset`, a Slurm job, `docker --cpuset-cpus`)
  or its cgroup's CPU quota (`docker --cpus`). They would take turns, and
  the timings would measure that.

### Fixed
- `--with-blas-incpath` and `--with-blas-libpath` lost to a
  distribution's library found by `configure` (BLIS, Netlib, NVPL, ArmPL,
  FlexiBLAS): with both installed, the system's library was linked, with
  the headers asked for. The options now come first in the search, ahead
  of a module's variables too.
- In a build directory where `configure` was rerun with another version,
  `bmb_report --version` kept the old one. A release tarball, always
  built from scratch, was not affected.

## [1.4.0] - 2026-10-08

### Added
- Single-precision and complex benchmarks: `bmb_saxpy`, `bmb_sdot`,
  `bmb_sgemv`, `bmb_sgemm`, `bmb_cgemm` and `bmb_zgemm`, with the same
  options and checks as the others. A complex multiply-add counts as 8
  real operations, so cgemm and zgemm compare with dgemm in GFLOP/s.
  Their results are checked against a reference in double, within a
  rounding bound for their precision; the report lists each operation's
  precisions side by side (sgemm, dgemm, cgemm, zgemm).
- The report shows the history of a library measured in three versions
  or more on the same machine: for each routine, its performance at the
  largest size all versions measured, oldest to newest, with a version
  slower than the one before beyond noise marked "slower".
- `blas-microbenchmark(1)` has a HARDWARE COUNTERS section: how to read
  them with `perf stat` or `likwid-perfctr` around a benchmark, and how
  two runs that differ only in `-i` give what one call costs.
- A FlexiBLAS backend (`--with-blas-backend=flexiblas`): one build
  measures every library FlexiBLAS can load, chosen at run time with
  `FLEXIBLAS=...`. The results name the library loaded (backend
  `flexiblas/openblas-openmp`), so the report shows each as its own
  series; the thread-count variables are that library's.
- `-L`/`--layout row|col`: store the matrices column-major and call
  CBLAS that way, as Fortran and LAPACK do, instead of the default
  row-major. A library may take another code path for each. The routines
  with a matrix record it (`# layout:`, `"layout"` in the JSON), check
  their results in either order, and the report keeps the two as two
  series.

### Fixed
- An explicit `-b` above 1 batched dtrmv, dtrsv, dtrmm and dtrsm, whose
  operand has to be restored before every call: it drifted inside the
  batch, and dtrmv came out 1.5× too fast. They now stay at one call per
  sample, with a warning that `-b` was ignored.

## [1.3.0] - 2026-10-05

### Added
- Repeated runs in the report: run the same command several times, each
  into its own file, and every point keeps all its runs. The curve still
  shows the fastest; a band shows the spread to the slowest, and the
  comparison with the reference tests each difference against that
  spread (Mann-Whitney U, two-sided, p < 0.05): a point within the noise
  is drawn hollow. It takes 4 runs of each, or 3 against 5; with fewer,
  the page says so. The raw data has a row per run.
- `-s` adds the median of the samples, as the last column (`median_s`
  in the JSON), so that a CSV read by position keeps its other columns.
- The CPU frequency governor and turbo are recorded with every result
  (`# frequency:`, and `governor` and `turbo` in the JSON `machine`
  object) and shown in the report's provenance table. When they let the
  frequency change during a run, a warning says so and gives the
  commands that fix it; the run goes on. `--version` says what the
  system exposes.
- `.github/REVIEWS.md`, the checklist every pull request is reviewed against.
- A code of conduct, the Contributor Covenant 3.0
  (`.github/CODE_OF_CONDUCT.md`); reports go through GitHub.
- Release tarballs carry a signed attestation of where they were built:
  `gh attestation verify blas-microbenchmark-<version>.tar.gz --repo
  MathieuCAISSA/blas-microbenchmark` checks the file came from this
  repository's release workflow, untouched.
- `.editorconfig`, for contributors' editors; `make check` holds every
  file in git to it.

### Changed
- `--verify` is on by default, as the check is in STREAM and HPL: every
  point is checked against a reference before it is timed, and a wrong
  result stops the run with exit status 2. `-C`/`--no-verify` turns it
  off. Every output now says `# verified:` unless `-C` was given.
- For contributors: the developer guide is split. `AGENTS.md` keeps what
  every change needs and points to one file per part of the project in
  `doc/dev/`; `make check` checks every link between them. The project's
  own tests moved to `tests/`, and the code of conduct, the security
  policy and the review checklist to `.github/`, in the repository and
  in the tarball.

### Fixed
- When memory ran out during `--verify`, pointers were computed from the
  failed allocation before it was checked: undefined behaviour, now
  gone. Found by cppcheck, which CI now runs, along with CodeQL.
- A thread-count environment variable that is not a whole number of
  threads (`OMP_NUM_THREADS=-2`, `99999999999`, `" 3"`) labelled the run
  with a wrong count, such as 4294967294 threads. It is now ignored with
  a warning, and the next variable is read.

## [1.2.0] - 2026-10-04

### Added
- `-c`/`--verify`: before timing each point, check that the library
  computes the right result there, against a reference computed
  independently (by random projection for level 3, at the cost of a level
  2 call). A wrong result stops the run with exit status 2 and writes no
  results file; verified results say so (`# verified:`, `"verified": true`).
- `bmb_report` shows which results were verified: a Verified column in
  the table of where the results came from (yes, no, or "1 of 3 files" for
  a series merged from several) and in the raw data, once any result was
  measured with `--verify`.
- `CONTRIBUTING.md`, `SECURITY.md`, `CITATION.cff` and this changelog,
  shipped in the release tarball too; issue and pull request templates.
- Releases carry a `SHA256SUMS` file for the tarball.

## [1.1.2] - 2026-10-04

### Fixed
- `make check` failed with a `--prefix` of more than about 190 characters:
  `test_man_install.sh` looked for the install path on one line, which it no
  longer is since 1.1.1. The programs and pages are the same as in 1.1.1.

## [1.1.1] - 2026-10-04

### Fixed
- `man blas-microbenchmark`: a long install path now wraps after a `/`
  instead of running past the edge, with groff warnings above the page.
- `man blas-microbenchmark`: the hyphen of a `-dev` version is escaped, so
  it is not rendered as a typographic hyphen. Releases were not affected.

## [1.1.0] - 2026-10-04

### Added
- Manual pages, installed under `<prefix>/share/man`:
  `blas-microbenchmark(1)`, also opened by `man bmb_<routine>`, and
  `bmb_report(1)`. `--help` points at them.
- A documentation site generated from them, with the outputs of real runs
  and the tests and CI described by their own sources:
  <https://mathieucaissa.github.io/blas-microbenchmark/>.

### Changed
- The README keeps what is needed to get started; the reference is in the
  manual pages.

## [1.0.0] - 2026-10-02

### Added
- `bmb_report`: any number of JSON results turned into one self-contained
  HTML page of charts — performance and bandwidth against size with the
  caches marked, each library against a reference, thread scaling, a
  heatmap of shapes, and the raw data.
- Every result records the machine: CPU, logical CPUs, NUMA nodes, caches,
  OS and date (never the hostname).
- `--label` (`-l`), to tell apart runs no automatic field can.
- JSON names the two dimensions (`dim1_label`, `dim2_label`).

### Changed
- **Without `-M`, level 2 and 3 sweeps measure square matrices only**, as
  `--help` always said; give both `-m` and `-M` for the grid.
- Text and CSV output start with more `#` comment lines.
- `bmb_report` reads 1.x results only, and says why it refuses the others.

## [0.6.1] - 2026-09-23

### Changed
- Documentation only: the install instructions and the reasons for the
  install layout.

## [0.6.0] - 2026-09-23

### Changed
- **How a number is measured**: each sample times a batch of calls, sized
  automatically, and the reported time is the fastest sample, not the mean.
  Numbers from 0.5.0 and earlier are not comparable.
- `-s` reports the mean, the standard deviation, the slowest sample and the
  batch size.
- CSV column names lost their trailing underscore.

### Added
- Every result names the backend and the BLAS library's own version string.
- `--batch`, and `-V`/`--version`.

### Fixed
- A size whose square overflowed `size_t` was accepted.
- A failed write of the results went unnoticed.

## [0.5.0] - 2026-09-22

### Added
- GFLOP/s for every routine that does arithmetic, GB/s for levels 1 and 2.
- Sweeps with a linear step (`min:max:step`) or an explicit list of sizes.

## [0.4.0] - 2026-09-22

### Fixed
- The end of a size range was never measured.
- Restoring an operand was timed along with the routine.
- `OMP_NUM_THREADS` was ignored by the OpenBLAS backend.
- Timings under half a microsecond printed as zero.
- Netlib against a static `libblas.a` did not link.

## [0.3.0] - 2026-09-22

### Changed
- The benchmarks install grouped by BLAS level under
  `<prefix>/libexec/blas-microbenchmark/level{1,2,3}`.

## [0.2.0] - 2026-09-22

### Added
- The Netlib reference BLAS backend, with a CBLAS layer of its own.
- `--with-blas-incpath`, and BLAS libraries found through the variables a
  cluster module sets.

## [0.1.1] - 2026-09-22

### Changed
- `configure` finds a BLAS loaded by a module; documentation rewritten.

## [0.1.0] - 2026-09-22

### Added
- 20 double-precision BLAS routines, levels 1 to 3, one executable each,
  with text, CSV and JSON output.
- OpenBLAS, BLIS, NVPL and ArmPL backends.

[Unreleased]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.12.1...HEAD
[1.12.1]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.12.0...v1.12.1
[1.12.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.11.0...v1.12.0
[1.11.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.10.1...v1.11.0
[1.10.1]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.10.0...v1.10.1
[1.10.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.9.0...v1.10.0
[1.9.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.8.0...v1.9.0
[1.8.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.7.0...v1.8.0
[1.7.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.6.1...v1.7.0
[1.6.1]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.6.0...v1.6.1
[1.6.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.5.0...v1.6.0
[1.5.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.4.0...v1.5.0
[1.4.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.3.0...v1.4.0
[1.3.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.2.0...v1.3.0
[1.2.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.1.2...v1.2.0
[1.1.2]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.1.1...v1.1.2
[1.1.1]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.1.0...v1.1.1
[1.1.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v1.0.0...v1.1.0
[1.0.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v0.6.1...v1.0.0
[0.6.1]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v0.6.0...v0.6.1
[0.6.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v0.5.0...v0.6.0
[0.5.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v0.4.0...v0.5.0
[0.4.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v0.1.1...v0.2.0
[0.1.1]: https://github.com/MathieuCAISSA/blas-microbenchmark/compare/v0.1.0...v0.1.1
[0.1.0]: https://github.com/MathieuCAISSA/blas-microbenchmark/releases/tag/v0.1.0
