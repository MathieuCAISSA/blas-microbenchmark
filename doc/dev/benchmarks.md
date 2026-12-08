# The benchmarks

How a benchmark is written, checked and measured. Start at
[AGENTS.md](../../AGENTS.md).

## Adding a new BLAS routine benchmark

A routine is a precision of a family, and a family is one source,
`src/c/level<N>/bmb_<family>.c`, compiled once for each precision the
table gives it (see *Other precisions: families*, below). Every source
follows the same shape (see
`src/c/level1/bmb_asum.c` for the simplest example,
`src/c/level2/bmb_trsv.c` for one with an in-place buffer,
`src/c/level3/bmb_syrk.h` for a two-real-dimension level 3 routine):

1. A `bmb_ctx_t` struct holding the routine's operands (`malloc`'d in
   `setup()`, freed in `teardown()`).
2. `setup(dim1, dim2, thread_count) -> void *`: allocate and fill inputs,
   through `bmb_fill`, or `bmb_operand*` for an operand a file can give,
   declared in the routine's table (`BMB_OPERANDS`), set `fill_alone` if
   its operands meet fixed values only, and give its family's operands to
   `test_bmb_input.sh`'s `inputs()`: see the notes on `--fill` and on
   operands from files under [Known measurement
   limitations](#known-measurement-limitations).
   `dim2` is `0` when the benchmark's `dim2_label` is `NULL`.
3. `call(void *ctx)`: exactly one call to the `cblas_*` routine and nothing
   else — this is what the timer wraps.
4. `reset(void *ctx)`, optional: restore whatever `call()` consumed. Run
   before every timed batch, outside the timing window (after it under
   `--cache cold`). Set `reset_every_call` as well if once per batch is
   not enough — see below.
5. `flops(dim1, dim2)` / `bytes(dim1, dim2)`, optional: the operation count
   and the minimum memory traffic of one call, for the `GFLOP/s` and `GB/s`
   columns. See below for which of the two a routine should declare.
   `footprint(dim1, dim2)`: the bytes of the operands one call touches,
   for `--cache cold`; level 3 declares it, having no `bytes`.

An extension of the BLAS (#171), a call some libraries have and others
not (`axpby`, `gemmt`), is marked `ext` in `routines.txt`. `configure`
probes for it as for the batched GEMM, declared in the header and
defined in the library, all four precisions, and defines
`HAVE_CBLAS_<FAMILY>`. Its source compiles the call only under that
define, and otherwise sets `missing` to the call's name: the program is
built and installed whatever the library, so that the install's layout
and the packages' lists do not depend on it, and skips (exit 77) with a
message, but under `BMB_COUNTS`, which calls nothing. Its tests begin
with `bmb_skip_missing`, and the tests of `src/c` that run every
benchmark pass it over with `bmb_missing` (`test_helper.sh`).

A routine whose inputs are of another type than its output (sbgemm,
#322) sets `input_type` and `accumulator_type`, which every output
records, and which `bmb_report` takes to mean that its own peak, double
precision's, does not apply. sbgemm is compiled as single precision, C's
and the accumulation's; its A and B are `uint16_t`, the fill rounded to
bfloat16, and its check projects through float copies of them: a
product of two bfloat16 values is exact in float, so single precision's
tolerance for K terms is all that is left. The `mkl` and `armpl` jobs
check they found it; Ubuntu's OpenBLAS is built without it. A and B go
to the call as `void *`, ArmPL typing a bfloat16 as `__bf16` where the
others take a 16-bit integer. To
try it elsewhere, build OpenBLAS with `make BUILD_BFLOAT16=1` and give
`configure` its prefix (`--with-blas-incpath`, `--with-blas-libpath`).
On a CPU without bfloat16 units (AVX512_BF16, AMX), OpenBLAS falls back
on generic code: 0.3.34's ran at 0.1 GFLOP/s on a Core Ultra 7 155U, a
1000 x 1000 product about 15 s, where 0.3.28's ran at 1.8. Keep its
sizes small there.

Every operand comes from `bmb_bench_alloc()`, aligned as `--align` says,
never from `malloc` (#163); the context itself, and `verify()`'s scratch,
may. A matrix gets its leading dimension from `bmb_bench_ld(outer,
inner, size)` — `inner` plus `--ld-pad`, 0 when the matrix would not fit
`size_t`, which `setup()` refuses with `bmb_bench_too_large()` before
allocating — and takes `outer * ld` elements. Every place that passes a
leading dimension (the call, `verify()`, `reset()`) uses the stored one,
never a dimension; a linear fill runs over `outer * ld` elements, so that
`--ld-pad 0` gives the values it always did, and an indexed one strides
by the leading dimension, the padding initialised too. `test_bmb_verify.sh`
checks every matrix routine padded, in both storage orders.
6. `teardown(void *ctx)`: free everything.
7. `verify(void *ctx, char *msg, size_t size)`: for `--verify`, make one
   call and check its result against a reference — see [Checking
   results](#checking-results---verify).
8. `main()`: fill a `bmb_benchmark_t` (routine name, dimension labels,
   whether `dim1` sweeps `--vector-size` or `--matrix-dim1`, its `level`,
   whose default size it takes (#165), and the function pointers above)
   and call `bmb_benchmark_main(argc, argv, &bench)`. `test_bmb_levels.sh`
   holds `level` to the routine's directory.

A size option is expanded into its explicit list of points while the
command line is parsed (`bmb_range_t` is a list, not a min/max pair), so
`bmb_bench.c` just iterates it and the four sweep forms — single, doubling,
linear step, explicit list — cost the loop nothing. Anything new in that
area belongs in `bmb_parse_range()`, not in the benchmark loop.

**Storage order (`--layout`, #7).** A routine with a matrix takes its
order from `bmb_bench_column_major()` in `setup()`: it stores the order
to pass CBLAS (`CblasRowMajor` or `CblasColMajor`, kept in an `int`,
since the enum's name differs between libraries) and its leading
dimensions — the number of columns of a matrix row-major, of rows
column-major (`dgemm`: `lda` is K or M, `ldb` N or K, `ldc` N or M). The
problem stays the same: same sizes, same triangle and transpose; only
its storage changes, and the fills are the same either way. `verify()`
passes the order to `bmb_verify_matvec()`, which reads element (i, j)
where that order puts it. A triangular or symmetric matrix must not be
symmetric in its values off the diagonal, or the upper triangle read one
way equals the other, and `--verify` cannot tell a library that ignored
the order (the triangular routines' `bmb_off_diagonal()`). Each of the
22 routines was seen to fail `--verify` with its call forced to
row-major under `--layout col`.

**Packed storage (#244).** spmv and tpsv keep one triangle of A in
N(N+1)/2 elements, row after row or column after column as `--layout`
says, with no leading dimension. They set `packed` in their
`bmb_benchmark_t`: the driver then ignores `--ld-pad` with a warning and
records no padding. `src/c/level2/bmb_packed.h` gives where an element
is kept, and the product their checks need, read straight from the
packed elements rather than from a dense copy: `--verify` is on by
default, and an N x N matrix of doubles would take twice the packed
one's memory, four times a float's.

**Band storage (#246).** gbmv and tbsv keep a band of K diagonals on
each side of the main one (gbmv, measured square with KL = KU = K) or
off it in a triangle (tbsv), each column of the matrix (or row, with
`--layout row`) a column (row) of the band array, of leading dimension
2K + 1 (K + 1), which `--ld-pad` pads. Their size is `nk`: `-m` is N,
`-M` is K. BLAS takes a K of N or more, the band reaching past the
corners, which a sweep without `-M` gives; their counts take only the
band's elements inside the matrix. `src/c/level2/bmb_band.h` holds the
index and the product their checks need, read from the band as
`bmb_packed.h` reads a packed matrix. gbmv refuses a K whose 2K + 1
diagonals would not fit an `int`, which the parser, bounding K alone,
does not.

**Other precisions: families (#6, #67, #166).** The routines of one
operation in several precisions are a family, written once:
`src/c/level3/bmb_gemm.c` is sgemm, dgemm, cgemm and zgemm, compiled once
per precision with `-DBMB_PREC_S`, `_D`, `_C` or `_Z`, which
`routines.sh` writes into the level's `Makefile.am` from the table's
`family` column. `src/c/common/bmb_prec.h` holds what the precision
changes:

- the real type, `bmb_real_t` (`float` for s and c), and the reals per
  element, `BMB_PARTS` (2 for complex, real part first, the layout of
  C99's complex types and of every CBLAS);
- an element's size, `BMB_ELEM_BYTES`, as a number the preprocessor can
  compare: only a routine of 16-byte elements checks its leading
  dimensions for itself (below);
- the CBLAS function and the routine's name, `BMB_CBLAS(gemm)` and
  `BMB_ROUTINE(gemm)`, and for a routine that returns a real from a
  complex vector, which BLAS names for both precisions (scasum, dznrm2),
  `BMB_CBLAS_REAL(asum)` and `BMB_ROUTINE_REAL(asum)`;
- scalars, stored as `BMB_PARTS` reals and passed as CBLAS takes them,
  by value or by address (`BMB_SCALAR`, `bmb_set_scalar`); an array is
  passed as `(const void *)`, which converts to whatever pointer type a
  library's `cblas.h` declares;
- the fill (`bmb_fill`), in the real type, as the one-precision files
  computed it;
- `--verify`'s references, tolerance and perturbation for the precision
  (`bmb_matvec`, `bmb_tolerance`, `bmb_perturb`, `bmb_scale`).

What is the operation's stays in its source, with `#if BMB_COMPLEX` or
`#if BMB_SINGLE` where the precisions differ in substance, as single
precision's scale in GEMM's check. Adding a precision BLAS has to a
family is one line of the table, and its `src/c/netlib/` entry point for
the Netlib build. Every routine is in a family: GEMM since #200, the
rest of level 3 since #201, level 2 since #202, level 1 since #203, each
checked to give exactly what its own file did (the corrupted check's values to the
digit, the counts, the copies `--cache cold` takes, every field the
clock does not change). The table has listed every precision BLAS has
of each family since #226, #228 and #230, but for rot, gbmv, tbsv and
tpsv, real only here: csrot and zdrot are not in every CBLAS, and the
complex band and packed solves are not written yet. A family BLAS has
in one kind of precision only, or that is real only here, stops at an
`#error` if asked for the other: ger, symv, syr, syr2, dot and spmv
are real, and rot, gbmv, tbsv and tpsv here (their complex counterparts, geru and
gerc, hemv, her, her2, dotc and dotu, are families of their own), dotc,
dotu, geru, gerc, hemv, her and her2 complex. hemv, her and her2 have
sources of their own (#238): their real counterparts' checks are
written in real arithmetic. her and her2 set the imaginary parts of A's
diagonal to zero, as BLAS does; their checks read A through the
Hermitian shapes, which ignore those parts, and check the other
triangle unchanged apart, as herk's does.

The Hermitian routines share their symmetric family's source: symm and
hemm, syrk and herk, syr2k and her2k, each pair from a header
(`bmb_symm.h`, `bmb_syrk.h`, `bmb_syr2k.h`) that its two sources
include, `bmb_hemm.c`, `bmb_herk.c` and `bmb_her2k.c` with `BMB_HERM`
defined (#209: CodeQL takes a source included as such for a mistake;
#242). That gives a Hermitian matrix, `A^H` for `A^T`, herk's alpha and
beta real and her2k's beta, as BLAS takes them, and her2k's second
product taking conj(alpha). A Hermitian A's diagonal has an
imaginary part, which a Hermitian matrix cannot have and BLAS does not
read; `--verify` ignores it too, so a library that used it would be
caught.

The conjugated and unconjugated complex routines share theirs the same
way (#236): dotc and dotu from `bmb_dotc.h`, `bmb_dotu.c` with
`BMB_UNCONJ` defined; geru and gerc from `bmb_geru.h`, `bmb_gerc.c` with
`BMB_CONJ` defined.

A level 2 check is a recomputation in double, so each operand is copied
into doubles first (`bmb_to_double`), exactly, from either precision.

Whatever its precision, a routine has its family's dimensions and
options.

**Arguments (#221).** A family that has a BLAS argument --trans, --uplo,
--side or --diag can choose says so in `main()`: `bench.args`, the
`BMB_ARG_*` it takes (`BMB_ARG_TRANS2` for GEMM's two transposes), and
`bench.trans_letters`, `BMB_TRANS_LETTERS` (C only in complex, where it
is not T again). The driver refuses an argument the routine does not
take, or a letter it does not, before anything runs; `setup()` reads
the run's with `bmb_bench_trans(i)`, `bmb_bench_uplo()`,
`bmb_bench_side()` and `bmb_bench_diag()`, which give the defaults (N,
U, L, N) when none was given, and passes them to CBLAS through
`BMB_CBLAS_TRANS()` and the others (`bmb_prec.h`). A transposed operand
is stored the other way round (GEMM's op(A) is M x K, so A is K x M), and
`verify()` reads it with the shape `BMB_VERIFY_OP()` gives. Counts that
depend on an argument read it too: GEMV's bytes swap x's and y's lengths
when A is transposed, and on the right (`--side R`) trmm's, trsm's,
symm's and hemm's A is N x N, M*N*(N+1) or 2*M*N*N FLOPs. A triangular
matrix's `verify()` shape is `BMB_VERIFY_TRI(uplo, trans, diag)`, and a
symmetric routine on the right checks `B*(A*r)` where it checks
`A*(B*r)` on the left (#222). `test_bmb_verify.sh` runs every
combination of the arguments a routine takes.

**Batches (#159).** A family with a batched form declares `BMB_ARG_BATCH`
and, in `bench.batch_modes`, the `--batch-mode`s this build can call
(`loop` always, the others as `configure` found them); the driver skips
the run (exit 77) for one it cannot, and refuses the options for a
routine without the bit. It also skips, before any call, a run with a
point a library is known to crash on in that mode
(`bmb_build_batch_crash()`, #330), saying which library and the upstream
issue; a crash is not a measurement, and a segmentation fault tells the
user nothing. GEMM keeps the batch's matrices one after the
other in one block, the same for every mode, so that the modes measure
the same data; each matrix has a fill of its own (its index added to the
fill's offsets), so that a library mixing them up is caught, and
`verify()` checks every matrix after the one call. Its counts are the
batch's (`bmb_bench_batch_count()` times one matrix's); a batch whose
matrices together would wrap `size_t` is refused in `setup()`. One
matrix in a loop is the plain call, to the digit. The outputs record the arguments a routine takes,
defaults included; `bmb_report` keeps the series of non-default ones
apart, so that a file from before them and a run with the defaults are
one series.

- `flops`: real operations. A complex multiply-add is 4 multiplications
  and 4 additions, so a complex routine counts four times its real
  counterpart (`cgemm`/`zgemm` `8*M*N*K` where `dgemm` counts `2*M*N*K`,
  `zherk` four times `dsyrk`), and their GFLOP/s are comparable.
- `bytes`: 4 per element in single precision, 8 in double, 8 in single
  complex and 16 in double complex.
- Sizes: the parser's ceiling keeps a d x d matrix of 8-byte elements
  within `size_t`, which covers `float`, `double` and single complex.
  A double complex element takes 16, so the z routines' `setup()` check
  their matrices with `bmb_bench_matrix_bytes()` and refuse, with a
  message (`bmb_bench_too_large()`), sizes from 2^30 up;
  `test_bmb_zgemm.sh` runs one.
- `verify()`: the reference stays in double, read from the float
  operands (`bmb_verify_matvec_single()`, `_complex()`,
  `_complex_single()`, every shape), and the result is compared in
  double. Two shapes are the complex ones' own: `FULL_H`, the conjugate
  transpose, and `HERM_UPPER`, a Hermitian matrix from its upper
  triangle, reading neither the lower one nor the diagonal's imaginary
  part; `HERM_LOWER` is the same from the lower triangle.
- Every shape has its other triangle (#216): `LOWER`, `SYM_LOWER`,
  `HERM_LOWER`, `UPPER_STRICT`, for the routines' `--uplo L`. A triangle
  takes modifiers, OR'ed onto it: `BMB_VERIFY_TRANS` and
  `BMB_VERIFY_CONJ_TRANS`, its transpose and conjugate transpose, read
  from where the triangle is stored, and `BMB_VERIFY_UNIT`, a unit
  diagonal, taken as 1 and not read. Each row sums what it reads in the
  order of its columns, so every shape that existed adds what it always
  did, in the same order: the 22 matrix routines' checks gave 1.8.0's
  values to the digit after the change.

Dimension conventions (`-m` and `-M`, and `-K` for GEMM alone, so the
other routines with 3 mathematical dimensions reuse one):

- Vector routines (level 1): `dim1_label = "Vector size"`, `dim2_label = NULL`,
  `use_vector_range = 1`.
- Square matrix routines (`dsymv`, `dsyr`, `dsyr2`, `dtrmv`, `dtrsv`):
  `dim2_label = NULL`, N comes from `dim1` (swept via `--matrix-dim1`).
- Two-real-dimension routines (`dgemv`, `dger`, `dsymm`, `dtrmm`, `dtrsm`):
  `dim1` = M, `dim2` = N.
- `dsyrk`/`dsyr2k`: `dim1` = N, `dim2` = K.
- `dgemm`: `dim1` = M, `dim2` = N, and K, which `-K` gives apart and is M
  otherwise (#215). K reaches the family's source through
  `bmb_bench_dim3(dim1)`, which the driver sets around each point, as
  `--layout` reaches it through `bmb_bench_column_major()`: no callback
  takes it as an argument. Without `-K`, GEMM's outputs are what they
  always were; with it, every row has a `dim3`, the result set a
  `dim3_label`, and `dim1` is labelled M alone (`dim1_label_dim3`).

For every two-dimension routine, `dim2` follows `dim1` point by point unless
`-M` was given, so `-m 512:2048` measures three square problems; `-M` turns
the sweep into the full grid. Until 1.0.0, `-M` silently copied `-m`'s
*range* instead, which made every such sweep the N² grid while `--help`
promised square matrices (#1, decision 3). If you touch `bmb_sweep_dim1()`,
keep the two cases apart.

If a routine overwrites one of its inputs in place (`dtrmv`, `dtrsv`,
`dtpsv`, `dtbsv`, `dtrmm`, `dtrsm`) or drifts over repeated calls (`dscal`), keep an
untouched template buffer and `memcpy` it into the working buffer — from
`reset()`, **never from `call()`**. For `dtrmm`/`dtrsm` that copy is
O(M·N), the same order as the routine's own memory traffic, so timing it
would put a large slice of pure `memcpy` into the reported figure.
Routines that merely accumulate into an operand (`daxpy`, `dger`, `dsyr`,
`dsyr2`, ...) don't need a reset: a small `alpha` (e.g. `1.0e-6`) keeps the
accumulation bounded for any iteration count, without a per-call copy.
Never use `alpha == 1.0` for `dscal`: some BLAS implementations
special-case it as a no-op fast path.

Then decide how often that reset has to run. Calls are timed in batches
(see *Known measurement limitations*), and `reset()` runs once per batch,
so the operand drifts across the calls inside one. Ask what that drift
does over a few thousand calls:

- trmv and trmm multiply the operand by A every time and trsv, tpsv,
  tbsv and trsm divide by it, in every precision, so it reaches infinity or denormals
  well inside a single batch — and denormals are where the hardware
  slows down and the timing stops meaning anything. They set
  `reset_every_call = 1`, which pins the batch to 1 call, even under an
  explicit `-b` (ignored with a warning; it used to apply, and timed
  dtrmv 1.5× too fast, #48).
- `dscal` shrinks its vector by `0.999999` per call, which needs about
  10⁸ calls to matter. It leaves the flag at 0 and gets batched.
- `srot` grows its vectors by `1 + 5e-8` per call (`c² + s²` in single
  precision), billions of calls from overflowing: batched too, x and y
  restored with each batch (#234).

Setting the flag when it isn't needed is not free: it puts the clock's own
cost back into every measurement, which is the whole point of batching.

### Which rate a routine declares

- `flops`: every routine that does arithmetic. Use the conventional BLAS
  operation counts (`2*M*N*K` for gemm, `K*N*(N+1)` for syrk,
  `N*M*(M+1)` for a left-side trsm, ...) — what the routine is *defined*
  to compute, not what a particular implementation issues. The copies,
  the swaps and `i?amax`, a search, declare none.
- `bytes`: levels 1 and 2 only. Count each operand read once and each
  result written once, the way STREAM does — no read-for-ownership — so
  the numbers are comparable with STREAM's. Level 3 must *not* declare it:
  with O(N³) work over O(N²) data the operands live in cache, so a rate
  built from compulsory traffic is not a bandwidth measurement and would
  be read as one.
- `footprint`: level 3 (#160). The bytes of the operands the call
  touches, not the copy `reset()` restores from. `--cache cold` counts
  its copies from it; without it, from half of `bytes`, a lower bound
  since `bytes` counts an operand at most twice. A routine with neither
  is refused under `--cache cold`.

`src/c/test_bmb_counts.sh` holds every routine of `src/c/routines.txt` to
these conventions, to the unit, at odd sizes and one large one (#205):
its FLOPs, its bytes or footprint, and the absence of what it must not
declare. The formulas there are written from the operation, the
element's size and whether it is complex, not copied from the sources,
so that turning routines into a family (#166) cannot change a count
unseen. A routine of a new operation needs its formula there; the test
fails for it until it has one. It reads the counts with
**`BMB_COUNTS=1`**, a testing aid like `BMB_VERIFY_CORRUPT`: each point's
`flops`, `bytes` and `footprint`, as the routine declares them (`-` for
none), are written to stderr instead of being measured, so nothing is
allocated whatever the size.

Sanity-check a new formula by comparing across routines rather than
eyeballing it: at a size large enough to leave the startup noise behind,
every level 3 routine should land on roughly the same GFLOP/s (the
machine's peak) and every level 2 routine on roughly the same GB/s. A
formula off by a factor of two shows up immediately as one routine
beating the rest.

A new family's source goes in its level's directory
(`src/c/level<N>/bmb_<family>.c`). Each routine has a smoke test,
`test_bmb_<routine>.sh`, in the level's directory for its precision
(`single`, `double`, `complex` or `complex16`, which is double-precision
complex), where its program is built: copy one from the
same directory, a single `bmb_check_run` call naming the binary
(`./<precision>/bmb_<routine>`, since tests run from the level's build
directory), the routine and how many data rows the sweep should produce;
`chmod +x` it.

Then add the routine to **`src/c/routines.txt`**, one line: its name,
level, precision, what `-m` and `-M` are (#199), and its family (see
below). A new precision of an existing family is that line, its smoke
test and its Netlib entry point; no source. Every list of the
routines is written from that table, between `BEGIN routines (...)` and
`END routines (...)` lines, by `src/c/routines.sh`, which `./autogen.sh`
runs before `autoreconf`:

- the level's `Makefile.am`: the program in `level<N>_PROGRAMS`
  (`<precision>/bmb_<routine>`), its `_SOURCES` (and, for a family, the
  `_CPPFLAGS` that give its precision), its test in `ROUTINE_TESTS`,
  which `TESTS` and `EXTRA_DIST` follow;
- `ROUTINES` in `man/Makefile.am`, which writes the `man bmb_<routine>`
  pages;
- the NAME line of `man/blas-microbenchmark.1.in`, and its two tables:
  the routines by level, and which dimension `-m` and `-M` are;
- the README's table of the benchmarks;
- the `LEVEL` and `FAMILY` tables of `src/report/report.html`, which
  name each routine's level and its operation and precision, the
  report's sections ordered by them;
- `DIRECTORY` in `packaging/reframe/blas_microbenchmark.py`, each
  routine's precision directory;
- `ROUTINES` in `packaging/reframe/blas_microbenchmark.py`;
- `ROUTINES` in `src/mcp/bmb_mcp.py`, with each routine's sizes and
  family, what `list_routines` gives;
- `ROUTINES` in `src/suite/bmb_suite.sh`, what `--level`, `--precision`
  and `--routine` select from.

Edit the table, never a list: `make check` fails while a list is not
what the table gives (`tests/test_routines.sh`), and the next run of
`routines.sh` would put it back. What is said about the routines in
prose, in the man page and here, is still written by hand. Then
`./autogen.sh` and rebuild.

**Keep the sizes in those scripts tiny.** They run on every `make check`,
and a benchmark asked for a big size allocates it for real: a test that
once passed `-v 1518500249` put two 12 GB buffers on a 15 GB machine and
froze it, on every single run.

`src/c/test_helper.sh` holds the assertions `bmb_check_run` makes — the
routine header, a timing column, the expected number of data rows, and
every field on those rows a positive number with exactly one nine-decimal
timing column. Exit status alone would accept a benchmark that printed
nothing, or one whose timings had collapsed to zero.

### Checking results (`--verify`)

`--verify` is **on by default** (`-C`/`--no-verify` turns it off; `-c`
stays, so that a command line can say it): STREAM and HPL check theirs,
and the check costs next to nothing. It checks each point before timing
it: the driver resets the
operands, calls the routine's `verify()`, and stops the run with exit
status 2 (`BMB_EXIT_WRONG_RESULT`) and no `-o` file if it reports a wrong
result. `verify()` makes one call on the very operands about to be timed
— same size, same thread count, same parameters — and compares the
result with a reference from `bmb_verify.h`:

- levels 1 and 2 are recomputed directly, about one call's work;
- level 3 is checked by random projection (Freivalds): `C*r` against
  `A*(B*r)` for a probe vector `r`, O(N^2) instead of O(N^3); trsm, trsv,
  tpsv and tbsv by their residual; `dger`, `dsyr`, `dsyr2` by projecting the
  whole matrix, which also covers the triangle they must not touch;
  `dsyrk`/`dsyr2k` project the triangle they must not touch before and
  after the call, and require it identical to the bit.

Every reference comes with the size of its terms (`|A||x|` for `A*x`), and
the tolerance is a rounding-error bound relative to that:
`bmb_verify_tolerance(terms)` is 2.3e-10 for a 65536-wide product. Do not
widen it to make a failure go away: a check that fails on a correct
library is a wrong reference, to be fixed.

A complex element's size is `|re| + |im|`, which bounds both real
products in each part of a complex product; a complex multiply-add
counts as two terms. A single-precision result uses
`bmb_verify_tolerance_single(terms)`, the same bound with the float
epsilon, 2^29 times wider, counting only the library's terms (the
reference, in double, adds nothing that matters). It is still a bound,
not a guess: a library summing a million floats one after the other,
as Netlib's `sdot` does, drifts by a relative 1e-3 on our data, and a
tighter tolerance would fail it. The price is that a single-precision
check catches a library computing the wrong thing, not one that is
slightly off: `sdot` leaving out one element of a million passes. For
`sgemm` and `cgemm`, the scale of the projection leaves out `|C||r|`
(`dgemm`'s has it): the library's error on `C` is bounded by the
tolerance times `|A||B|`, so on `C*r` by the tolerance times
`|A|(|B||r|)`.

**`BMB_VERIFY_CORRUPT=1`** makes every `verify()` alter one element of the
library's result by a relative 1e-6 (`bmb_verify_perturb()`) before
comparing; in single precision it doubles it, plus one
(`bmb_verify_perturb_single()`), since the projection of a float `cgemm`
does not see even 1e-1 in one element of a 64 x 64 `C`. It exists so
that `src/c/test_bmb_verify.sh` can prove each check fails when it
should. A new routine's `verify()` must call `bmb_verify_perturb()` or
`bmb_verify_perturb_single()` on its result, or that test fails for it.
Beyond the hook, each check was also seen to catch a real wrong
computation — a transposed `dgemm` or `sgemm`, a `cgemm` or `zgemm`
conjugating an operand, a `dsyrk` or `dsyr2` on the wrong triangle, a
`dtrsv` solving with the transpose, a `saxpy` with twice its alpha.

**`BMB_VERIFY_SKIP=1`** makes the `verify()` of a routine that updates
its operands skip its call (`bmb_verify_skip()`), which its check has to
report: a check that cannot tell no call from the call is one whose
update falls inside its tolerance (#239). The corruption hook could not
show that, adding |v| + 1 in single precision. A new routine that
updates its operands guards its `verify()`'s call with
`if (!bmb_verify_skip())`; the reductions (asum, dot, nrm2, iamax),
which return a value of their own, do not. axpy, scal, ger, geru, gerc,
syr, syr2, her and her2 keep a small alpha (or one near 1) so that
repeated calls do not drift; in single precision their update fell
inside the tolerance, and their `verify()` now calls with an alpha of
order 1, giving the timed one back after.

**A library that computes wrong** is what `--verify` is for: the
benchmark stops, exit 2, and the tests take that for a failure, as they
must for any library CI builds. A bug of a library that its upstream
has fixed, in versions CI still meets, goes in `bmb_known_wrong`
(`src/c/test_helper.sh`): the routine, the arguments, the versions
before the fix, the upstream issue in a comment, and the message
`--verify` must give. The tests then require that message in place of a
pass, so the bug is still seen to be caught, and fail once a version
that should have it does not: the rule is then wrong. OpenBLAS's gemmt
before 0.3.29 filled the other triangle row-major (#4905), and before
0.3.30 conjugated B in place (#5143), the Fedora FlexiBLAS job's 0.3.29
among them; FlexiBLAS does not say which OpenBLAS it loaded, so there a
pass is taken too. Its `cblas_?gemm_batch_strided`, from 0.3.31 to
0.3.34, refuses column-major calls (#5979, fixed for 0.3.35), and its
complex one does not scale the strides (#6214, reported from here,
fixed for 0.3.35: its upper bound goes in once 0.3.35 is out and tested,
#332). A development build, `0.3.34.dev`, counts as the release it
leads to. Kokkos Kernels' trmm ignores `--diag U` and multiplies by the
stored diagonal, in every version so far (kokkos/kokkos-kernels#3432,
reported from here, #369): no bound yet; its own kernel only, a build
with a TPL handing every trmm to the library (#370). A bug nobody has reported upstream is
reported first; it does not go in the list to make CI green.

## Known measurement limitations

Recorded here so they are not mistaken for bugs, and not "fixed" without
weighing what the fix costs.

- **Warm-up and samples by time (#164).** `--warmup-time` (0.2 s by
  default) spins the first point of each thread count, once, rather than
  every point: a sweep of 256 points would otherwise pay it 256 times,
  and the CPU stays at its clock while it is busy. It replaces part of
  the thread start-up a first call paid anyway: `make check` takes no
  longer with it. `--min-time` and `--max-spread` take samples past
  `-i`; the spread is judged each time the samples have doubled
  (sorted in place, O(n log n) in all), on 10 at least, and is the IQR
  over the median, since the coefficient of variation of thousands of
  ddot samples stayed above 100 % on the development machine, a few
  preempted ones keeping the standard deviation up. The buffer for them
  is 100000 samples, set aside whole, so that the allocations a run
  makes do not depend on its timing (`test_bmb_alloc_failures.sh` counts
  them).
- **Hot by default, cold on request (#160).** By default every call
  reuses the operands of the last, so a size that fits in a cache is
  measured from it. `--cache cold` sets up enough copies that the others
  reach twice the last-level cache (`BMB_COLD_REACH`, read from the
  machine block) and rotates over them, one call each; it keeps the
  batch, so the clock is amortised as hot, and a loop of its own, so a
  hot run carries none of the rotation's bookkeeping. `reset()` runs
  right after a copy's call, in the order the copies are used next, so
  that it does not bring them back into the cache. At most 16384 copies
  (`BMB_COLD_MAX_COPIES`): below the size where that falls short, a
  warning says the points are partly warm, and `copies` in the results
  shows by how much. Hardware prefetchers still see each copy's own
  accesses: cold means out of the caches, not unpredictable. Measured on
  the development machine (OpenBLAS, one thread): daxpy at 4096 goes
  from 51 GB/s hot to 11.5 cold, below the 26 GB/s it streams at 16M,
  since a small cold vector waits for memory more than it streams from
  it.

- **The fill (#335).** Every operand goes through `bmb_fill()` or,
  for the right-hand sides of the solves and scal's vector,
  `bmb_fill_rhs()` (`bmb_prec.h`), which read `--fill` from
  `bmb_bench_fill()`: a new routine fills its operands through them,
  not by hand, or `--fill` does not reach it. The triangular matrices
  keep their own values (`bmb_off_diagonal()`, a diagonal of N + 1),
  which the solves need. `random` hashes the element's index and the
  operand's offset (SplitMix64's finaliser) to 24 bits, exact in a float,
  so that both precisions get the same values. `subnormal` scales the
  pattern by `BMB_SUBNORMAL` (2^-520 in double, 2^-64 in single), or by
  its square for a routine with `fill_alone` set: one whose operands
  meet fixed scalars or a fixed matrix only, and would otherwise make
  normal products. The first call of the fill tells `bmb_verify_close()`
  the slack subnormal rounding needs (`bmb_verify_set_subnormal()`): a
  relative `BMB_SUBNORMAL_SLACK`, eight smallest subnormals over the
  smallest nonzero product, and `tol` smallest normals in absolute,
  which covers the products with alpha 1e-6 that round to nothing.
  Measured on the development machine (OpenBLAS, one thread): dgemm at
  500 from 29.7 GFLOP/s to 0.21, ddot at 10^6 from 1.1 to 0.2; zero made
  dgemm faster, at 48.6.

- **Operands from files (#336).** A routine that reads an operand fills
  it through `bmb_operand()`, `bmb_operand_vector()` or
  `bmb_operand_rhs()` (`bmb_prec.h`), `bmb_operand_band()`
  (`bmb_band.h`) or `bmb_operand_packed()` (`bmb_packed.h`): the values
  `--input` gives it, from `bmb_bench_input()`, or else the fill. A
  triangular matrix keeps its own values and then calls
  `bmb_operand_file()`, which overwrites them only when a file gives
  them. Its `main()` declares the operands a file can give, with
  `BMB_OPERANDS(bench, operands)`: each one's name and the sizes of its
  matrix as stored and passed, `BMB_DIM_1`, `_2`, `_3` or `_ONE` for a
  vector's columns, others under `--trans` or `--side R`
  (`bmb_operand_spec_t`, `bmb_bench.h`). The driver (`bmb_in_check()`,
  `bmb_bench.c`) infers each set's sizes from these and refuses files
  that disagree, before anything runs; a band's K it reads from the
  values. The reader (`bmb_input.c`) takes Matrix Market's dense files
  and NumPy's, row by row into doubles, and hashes them with its own
  SHA-256. `test_bmb_input.sh` gives every routine its operands from
  files, its family's in `inputs()`: a new family goes there too.

- **Star mode (#173).** `--star` forks the instances in
  `bmb_star.c`, N for a `-t` count of N, each pinned with
  `sched_setaffinity` before it allocates, so its operands are first
  touched on its core. Processes, not threads: an instance has its own
  library state, and none waits on a lock the library takes for
  another's call. They agree through a page shared before `fork()`: a
  barrier that spins (each has its core, and one woken by the kernel
  starts tens of microseconds late) and `bmb_star_max()`, the largest of
  a value each passes, which every step that decides what is measured
  goes through, so that all take the same steps: a setup that failed in
  one, a wrong result, the batch, each sample's time. A sample is the
  slowest instance's time; the stopping rules of `-T`, `-e` and `-E` see
  the same samples in all, and so stop together. Instance 0 sends its
  rows down a pipe to the calling process, which prints and saves them
  and measures nothing. An instance that ends before all have reached
  `bmb_star_finish()`'s barrier (killed, or an `exit()` in the library)
  would leave the others waiting forever: the calling process stops
  them, and each dies with it (`PR_SET_PDEATHSIG`). `BMB_COUNTS` starts
  no instance.
- **The clock is not free.** An empty timed region costs tens of
  nanoseconds. `bmb_bench.c` therefore times a *batch* of calls and divides,
  with the batch size calibrated per data point (two passes: the first
  reading carries the clock's cost and would leave the batch too small).
  `--iterations` counts samples, not calls. Routines that set
  `reset_every_call` are pinned to a batch of 1, so at very small sizes
  their numbers still carry the clock -- that is the price of restoring an
  operand that would otherwise reach infinity or denormals inside a batch.
- **The reported time is the fastest sample.** Not the mean: a batch lasts
  long enough that one scheduling hiccup inflates a sample by a large
  factor, and a handful of samples then drags the mean with it. Measured on
  the development machine, three runs of ddot at n=1024 gave means of 2949,
  396 and 131 ns for fastest samples of 163, 121 and 127 ns. Don't "fix"
  this back to a mean without re-measuring that. The median and the
  quartiles go with it in every output (#161: interpolated as R's type 7,
  the median computed apart so that two samples give their mean to the
  last bit); `-s` adds the mean, the standard deviation and the slowest.
  Variability across whole runs is the report's (#4: repeated runs, a
  band, a Mann-Whitney U test).
- **The run block (#161).** Every output says how it was measured: the
  command line (the program by its basename), `-x`, `-w`, `-i`, `-T`,
  `-e`, `-E`, `-b`, `-k`, `-a` and `-p`, the compiler and the CFLAGS
  configure ended with (`BMB_CFLAGS`, escaped for
  C in `configure.ac`), the affinity as `/proc/self/status` lists it, and
  the variables of `bmb_run_variables` in `bmb_print.c` that are set. A
  variable that changes what a library does goes in that list, and in
  the man page's OUTPUT, which `test_man_content.sh` holds to it.
- **First-touch NUMA.** `setup()` allocates and fills operands from the
  main thread, so every page lands on that thread's node. Thread-scaling
  numbers on a multi-socket machine are therefore pessimistic. Making the
  fill loops NUMA-aware means guessing how the BLAS library will
  distribute its own threads, which differs per implementation — so the
  man page tells users to run under `numactl` instead. Reasoned from the
  code, not measured: no multi-socket machine has been available.
- **No hardware counters (#8).** Reading them is left to `perf stat`
  and `likwid-perfctr`, run around a benchmark; the man page's HARDWARE
  COUNTERS section gives the recipe (two runs differing in `-i`, with
  `-b 1`, so that their difference is the timed calls alone). A built-in
  `--counters` was weighed and left out: WSL and CI runners, being
  virtual, expose no counters, so it could only ever have been tested
  saying "not available".
- **No CPU affinity.** Nothing sets it; the man page points at
  `OMP_PROC_BIND`/`OMP_PLACES` and `taskset`. Setting affinity from inside
  the benchmark would fight whatever the BLAS library does with its own
  threads.
- **Write failures.** Results are written to stdout as they are measured
  and to `--output` at the end. Both are checked (`ferror`, and `fclose`
  for the file, which is where a buffered write actually reaches the
  disk), and either failure makes the process exit non-zero: a table
  truncated by a full disk must not look like a successful run. `/dev/full`
  is the easy way to test that.
