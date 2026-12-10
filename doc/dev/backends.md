# Backends

How each BLAS library is found, linked and named. Start at
[AGENTS.md](../../AGENTS.md).

| Backend | `configure` flag | Verified |
| --- | --- | --- |
| OpenBLAS | `--with-blas-backend=openblas` (default via `auto`) | CI, `openblas` job |
| BLIS | `--with-blas-backend=blis` | CI, `blis` job |
| AOCL-BLAS | `--with-blas-backend=aocl` | CI, `aocl` job (built from AMD's sources) |
| Netlib | `--with-blas-backend=netlib` | CI, `netlib` job |
| NVPL | `--with-blas-backend=nvpl` | CI, `nvpl` job (`ubuntu-24.04-arm`) |
| ArmPL | `--with-blas-backend=armpl` | CI, `armpl` job (`ubuntu-24.04-arm`) |
| FlexiBLAS | `--with-blas-backend=flexiblas` | CI, `flexiblas` job (Fedora container), under OpenBLAS, BLIS and Netlib |
| Intel MKL | `--with-blas-backend=mkl` | CI, `mkl` job (oneAPI from Intel's apt repository) |
| Kokkos Kernels (on the CPU) | `--with-blas-backend=kokkos-kernels` | CI, `kokkos-kernels` job (built from Kokkos's release tarballs; native, TPL on OpenBLAS, Serial) |
| GPU libraries (cuBLAS, rocBLAS, MAGMA, …) | — | Planned for 2.0 (#87) |

`--enable-ilp64` (#172) builds against the library's 64-bit integer
interface instead, for OpenBLAS (`ilp64` job: Ubuntu's
libopenblas64-pthread-dev) and MKL (`mkl` job, a second build); any other
backend is refused, rather than built against an interface the
benchmarks would pass the wrong integers to:

- **OpenBLAS**: Debian and Ubuntu's `openblas64-<variant>` include and
  library directories are probed, as BLIS's are, then `libopenblas64` or
  `libopenblas` (a `+ilp64` build keeps the name); its `cblas.h` must
  make `blasint` 8 bytes, or `configure` refuses it. Ubuntu 24.04's
  package ships its `openblas64_config.h` as `openblas_config.h`, which
  its `cblas.h` does not find: the `ilp64` job links it under the name
  asked for.
- **MKL**: `-DMKL_ILP64` and `libmkl_gf_ilp64` in place of `_lp64`.

The benchmarks pass every dimension, increment and leading dimension as
`bmb_int` (`bmb_prec.h`): the library's own type in an ILP64 build,
`MKL_INT` or `blasint`, which are `long long` and `long` and so not each
other's for the batched calls' arrays; `int` otherwise. The parser then
takes a vector past 2^31 elements, up to what two of 16 bytes can be
sized to (`SIZE_MAX / 32`); the matrices' ceiling, the square that
`size_t` can size, is below 2^31 either way. `--version` and every result
say the width (`Integers:`, `# integers: 64-bit (ILP64)`,
`"blas_int_bits"`). `test_bmb_size_limits.sh` checks the vector past 2^31
under `BMB_COUNTS`, which allocates nothing: run, it would be 16 GB.

Every backend is reached through the CBLAS interface, so the same
`bmb_<family>.c` files link against whichever one `configure` picks; only
`configure.ac`'s detection logic and `bmb_threads.c`'s thread-control
dispatch differ per backend.

Each backend also has to be *nameable*: `configure` resolves the selected
one into `BMB_BLAS_BACKEND` (`auto` becomes whatever `AC_SEARCH_LIBS`
actually linked, since "auto" is not an answer anyone can act on later),
and `BMB_CHECK_BLAS_VERSION_API` probes the call that library exposes its
own version string through. `bmb_build.c` turns both into the provenance
block every result carries. A new backend must set the name; the version
string is a bonus where the library has one (OpenBLAS's
`openblas_get_config()`, BLIS's `bli_info_get_version_str()`) and NULL
where it does not. The kernels its dispatch chose at run time are a
bonus too (#162, `bmb_build_kernels()`): OpenBLAS's
`openblas_get_corename()`, BLIS's and AOCL-BLAS's
`bli_arch_string(bli_arch_query_id())`, MKL's
`mkl_cbwr_get_auto_branch()`, which follows `MKL_ENABLE_INSTRUCTIONS`
(`AUTO` where MKL names no branch, as on AMD CPUs, #187), each detected
by `configure`. Whether a build has one is fixed when it is built, so
`bmb_build.h` defines `BMB_BUILD_HAS_KERNELS` and the outputs test it in
the preprocessor; it is undefined for Netlib, NVPL and ArmPL, which have
no such call, and for FlexiBLAS, which loads its library where the
benchmark cannot reach it. Debian's BLIS 0.9 aborts with any
`BLIS_ARCH_TYPE` set, so only OpenBLAS's and MKL's overrides are tested
(`test_bmb_kernels.sh`).

Batched GEMM (#159) is MKL's signature everywhere it exists:
`cblas_?gemm_batch` (MKL, BLIS, AOCL-BLAS, NVPL, OpenBLAS from 0.3.28)
and `cblas_?gemm_batch_strided` (MKL, NVPL, OpenBLAS from 0.3.31).
`configure` defines `HAVE_CBLAS_GEMM_BATCH` and
`HAVE_CBLAS_GEMM_BATCH_STRIDED` when the CBLAS header declares the four
precisions' calls and the library links them: a call taking arrays must
not go through an implicit declaration. BLIS's prototypes differ from
MKL's in their constness and integer type, so `bmb_gemm.c` passes the
arrays as `void *`. Netlib has neither, and a build without one skips
the mode (exit 77) rather than measure something else; the `mkl` job is
where `strided` runs, the `blis` job `group` (`test_bmb_gemm_batch.sh`).
OpenBLAS 0.3.28 to 0.3.34 built with `DYNAMIC_ARCH`, as distributions
build it, crashes on a batch whose M x N x K is at most 100^3 (#5980
for the group call, #6086 for the strided one, fixed for 0.3.35):
`bmb_build_batch_crash()` recognises it from its version string, and the
driver refuses a run with such a point, exit 77 and why (#330); the
`man` job, on Fedora's 0.3.34, runs `test_bmb_gemm_batch.sh` against it.

The machine side of the provenance lives in `bmb_machine.c`, probed once per
run: CPU model, logical CPUs, NUMA nodes, cpu0's caches, the CPU frequency
governor and turbo, `uname`, and the date. Three rules there:

- **Every field is best effort and omitted when unreadable** — never
  guessed, never written empty. A container without sysfs cache entries is
  a legitimate "unknown", which is why `test_bmb_machine` checks only what
  every Linux box guarantees plus the sanity of whatever was recorded on
  the real machine, and exact values on the fake trees in
  `src/c/common/fixtures/machine/`.
- **On aarch64 there is no `model name`** in `/proc/cpuinfo`, only
  implementer and part codes, so the probe records them raw:
  `implementer 0x41, part 0xd49` on GitHub's arm64 runners (an ARM
  Neoverse-N2). **Never change that form.** The CPU string is part of the
  report's series key, and rewriting it — even into a nicer name — would
  stop files from the same machine merging across versions. Translating
  codes into names is the report's job, for display only (#1, decision 4).
  The `Provenance` step of each CI job prints what every runner reports.
- **No hostname, ever** (#1, decision 4). Reports get shared, and on a
  cluster identical nodes have different names.

**The frequency** (#3) is the governor of every CPU that has one
(`cpuN/cpufreq/scaling_governor`; the distinct ones, sorted and joined by
`/`, when they differ) and turbo, read from `intel_pstate/no_turbo` or,
for acpi-cpufreq and amd-pstate, `cpufreq/boost`. When either lets the
frequency move during a run, the benchmark warns on stderr with the
commands that fix it, and runs anyway: a laptop still gets numbers, and
the provenance says under what conditions. Neither is part of the
report's series key, so files from versions that did not record them
still merge; the report lists each condition a series' files ran under
instead. Virtual machines, WSL and most CI runners expose neither, which
`bmb_<routine> --version` says ("Frequency: not exposed by this system").

**The CPUs the process may use** (#88) are not the logical CPUs: in a
container, a Slurm job or under `taskset`, `sysconf` still counts the
host's. The probe reads the affinity (`Cpus_allowed_list` in
`/proc/self/status`: taskset, cpusets, Slurm, `docker --cpuset-cpus`)
and caps it by the cgroup v2 CPU quota (`cpu.max`: `docker --cpus`,
systemd's `CPUQuota`) of the process's cgroup and of every one above it,
since a parent's quota binds its children; a quota of 2.5 CPUs allows 3
threads at once. In a container with its own cgroup namespace, which
Docker gives by default, `/proc/self/cgroup` says `0::/` and the
container's quota is the root's `cpu.max`. cgroup v1 quotas are not
read. The count is not recorded in the results, only compared with the
largest `-t` before the run (`bmb_threads_check_usable()`): more threads
than that get a warning, except under a backend that takes no thread
count (Netlib, also when FlexiBLAS loaded it).

**`BMB_MACHINE_ROOT=DIR`** makes `bmb_machine()` probe `DIR/proc` and
`DIR/sys` instead of the real ones, as `test_bmb_machine` does through
`bmb_machine_probe_at()`. It is a test hook, so that the output and the
warnings can be checked against the fixtures in
`src/c/common/fixtures/machine/` (`test_bmb_output_formats.sh`,
`test_bmb_threads_env.sh`, `test_bmb_cache.sh`,
`test_bmb_alloc_failures.sh`, `test_bmb_bench`, and the report's render
test); it is not in
the man page. The logical CPU count,
the OS and the date still come from the real system.

`--label` is the escape hatch for what no probe can see. It goes on a
comment line of the text and CSV output, so it refuses control characters:
a newline in it would turn the rest of that line into data rows.

**Netlib** is the exception in how it gets that interface. Reference BLAS
is a Fortran library; some distributions bundle a CBLAS layer in it
(Debian/Ubuntu do — declared by `cblas-netlib.h`, *not* `cblas.h`, which is
why a plain search for `cblas.h` finds nothing and why this guide previously
claimed no such layer existed at all), but source builds and cluster
modules often have none. So `src/c/netlib/` provides the `cblas_*` entry
points itself, forwarding to the Fortran symbols, and that directory goes
on the include path ahead of everything else only for this backend, so its
`cblas.h` never shadows a real one. One code path, works either way.

What that backend gets wrong easily:

- Plain `-lblas` on Debian/Ubuntu goes through `update-alternatives` and
  normally resolves to *OpenBLAS*, silently benchmarking the wrong library.
  `configure` therefore looks for the reference build's own directory
  (`/usr/lib/*/blas`) first. If you touch that probe, check what
  `ldd src/c/level3/double/bmb_dgemm` actually resolves to.
- The shim translates row-major CBLAS calls to the column-major Fortran
  ABI. Getting a flip wrong yields a transposed or mirror-triangle result
  silently, with no crash. `src/c/netlib/test_netlib_cblas.c` compares the
  shim against naive reference implementations for exactly this reason, and
  runs as part of `make check` for this backend — every mapping it covers
  has been confirmed to fail when deliberately broken, so treat a failure
  there as real. Add a case for any routine you add to the shim; a mapping
  with no test is a mapping nobody has checked.
- A complex matrix asked for row-major with its conjugate transpose
  (`--trans C` on gemv, trmv and trsv) has no Fortran flag once flipped:
  the buffer read column-major is `A^T`, and `A^H` is its conjugate. The
  shim conjugates the vectors around a call with `N`, as reference CBLAS
  does, but in place rather than on a copy, so that the timed call
  allocates nothing (#228). Level 3 needs none of it: swapping the
  operands keeps each one's flag (the comment above `cblas_cgemm`).
- The shim declares the hidden `CHARACTER` length arguments the *GNU*
  Fortran ABI appends. A netlib built with ifort/ifx uses a different
  convention, so that combination is untested — if someone reports it, this
  is where to look. The same goes for a `REAL` function such as `sdot_`:
  gfortran returns a float, a library translated by f2c a double.
- A shared `libblas.so` carries its own Fortran runtime; a static
  `libblas.a` does not, and leaves `xerbla`'s `_gfortran_*` symbols
  dangling. `configure` tries the plain link first and retries with
  `-lgfortran`, so don't "simplify" that into a single unconditional
  `-lgfortran` — that would make a Fortran runtime a hard requirement for
  everyone.

**MKL** (#65) has a CBLAS but no `cblas.h`: it declares it in
`mkl_cblas.h`. `src/c/mkl/cblas.h` includes that, and goes on the include
path only for this backend, as `src/c/netlib` does (`BMB_CBLAS_CPPFLAGS`).

- Where it is: `/opt/intel/oneapi/mkl/latest` from Intel's repository,
  `$MKLROOT` (set by `setvars.sh`, modules and Spack, `lib` or, before
  2024, `lib/intel64`), `/usr/include/mkl` from Debian and Ubuntu's
  `libmkl-dev`. Both of the first two installed, Intel's wins.
- What is linked: `-lmkl_gf_lp64 -lmkl_gnu_thread -lmkl_core -lgomp`,
  Intel's link line for GCC with the GNU OpenMP layer and 32-bit integers.
  Not `-lmkl_rt`: by default it loads Intel's OpenMP runtime, a second one
  next to GCC's.
- Threads: `mkl_domain_set_num_threads(n, MKL_DOMAIN_BLAS)`, the highest
  of MKL's controls, so the count recorded is the one it was given;
  without `-t`, `MKL_NUM_THREADS` then `OMP_NUM_THREADS`, MKL's order. A
  `MKL_DOMAIN_NUM_THREADS` it overrides gets a warning. `MKL_DYNAMIC`
  (MKL may use fewer threads on a small problem) is left as MKL has it.
- The version is `mkl_get_version_string()`'s.

**AOCL-BLAS** (#66) is AMD's fork of BLIS, with BLIS's interface:
`cblas.h`, `bli_thread_set_num_threads()`, `bli_info_get_version_str()`
(which says `AOCL-BLAS 5.3.2 Build …`). It is a backend of its own
rather than BLIS found elsewhere, so that its results say `aocl` and
never merge with BLIS's in the report, and because what it links
differs:

- What is linked: `-lblis-mt`, its OpenMP build. Its `libblis` is the
  single-threaded one, which would ignore `-t`; it is taken only when
  there is no `libblis-mt`, with a warning. The checks for the thread
  and version calls run against whichever was linked
  (`AC_CHECK_FUNCS`), and define the same macros as BLIS, so
  `bmb_threads.c` and `bmb_build.c` need nothing of their own.
- Where it is: no distribution packages it. AMD's installer puts the
  headers in `include`, a build from source in `include/blis`;
  `configure` reads `AOCL_ROOT` (and `AOCL_INCDIR`, …) and Spack's
  `AMDBLIS_ROOT`, and adds `include/blis` under either when its
  `cblas.h` is there, with `-isystem`: its `cblas.h` has BLIS's unused
  static helpers.
- Threads: `BLIS_NUM_THREADS`, then `OMP_NUM_THREADS`, as BLIS.
  **AOCL Dynamic**, built in by default, may run a small problem on fewer
  threads than it is given, as `MKL_DYNAMIC` does; only a library built
  with `--disable-aocl-dynamic` turns it off.
- CI builds it from AMD's sources (`amd/blis`, a release pinned by
  commit) as AMD does: the `amdzen` configuration (every Zen generation,
  chosen at run time, and a generic path for other CPUs), OpenMP, CBLAS.
  The job checks that `libblis-mt` is linked and that 4 threads take
  clearly less time than 1.

For users, the site's guide `man/site/kokkos.html` (#381) explains what
is measured, its own kernels or a TPL, and how to build and compare
them; what follows is how the backend does it.

**Kokkos Kernels** (#367, milestone 1.12.0) gives BLAS as C++ templates
on Kokkos views (`KokkosBlas`), run on whatever execution space Kokkos
was built for; on the CPU, OpenMP or Serial. It has no CBLAS interface,
so `src/c/kokkos` is one, as `src/c/netlib` is one over the Fortran
reference BLAS, and the benchmark sources do not change:

- **The layer.** `bmb_kokkos_cblas.cpp`, compiled in C++20 with what
  Kokkos was built with (`-fopenmp`), defines the `cblas_*` calls
  KokkosBlas has, over unmanaged `Kokkos::View`s of the benchmark's own
  buffers in host memory. Each call is fenced before it returns, as a
  CBLAS call has finished when it returns. Its `cblas.h` is Netlib's
  declarations, with C linkage for the C++ that defines them.
- **What it lacks.** `configure` lists the routines the layer gives
  (`bmb_given`) and defines the others of `routines.txt` as
  `BMB_BACKEND_MISSING`: their benchmarks exit 77 before any call
  (`bmb_build_missing()`), as an extension a library lacks does, and
  `test_helper.sh`'s `bmb_missing` skips them. Their `cblas_*` symbols,
  which every benchmark links, are stubs that abort if one ever runs
  (`bmb_kokkos_missing.c`). #368 and #369 move routines from one list to
  the other. A routine is given only where KokkosBlas computes what BLAS
  does: at level 1 (#368), not copy (`Kokkos::deep_copy`, outside
  KokkosBlas), not dotu (its dot conjugates), not icamax or izamax (it
  takes the modulus, BLAS |re| + |im|). Its iamax counts from 1, CBLAS
  from 0, and the layer converts. A complex scalar is copied, never read
  through a cast: `Kokkos::complex<double>` is aligned to 16 bytes, a
  CBLAS one to 8, and zscal crashed on it. At levels 2 and 3 (#369):
  gemv, ger (geru, gerc through `"H"`), syr and syr2 (her and her2
  through `"H"`), gemm, trmm and trsm; a row-major matrix is a
  `LayoutRight` view, its leading dimension the layout's stride, which
  Kokkos Kernels instantiates on demand (its ETI is not exclusive) and
  its TPL path takes too, so row-major is what a Kokkos code with
  row-major data gets, on both paths. Its trmm ignores `--diag U`
  (kokkos/kokkos-kernels#3432, reported from here), which
  `bmb_known_wrong` holds `--verify` to catch. Its gemm of one column
  of B and C takes a GEMV over that column as a contiguous vector, which
  in a padded `LayoutRight` view it is not: wrong, with a TPL or not, as
  `KokkosBlas::gemm` does it before either (kokkos/kokkos-kernels#3442,
  reported from here, #413), and declared the same way. `bmb_kk::gemm`
  takes only a contiguous column so, the fix suggested upstream.
- **Threads.** Kokkos starts on the first `bmb_threads_set()`, in the
  process that measures, after `--star`'s fork, outside the timing. Each
  point's calls run on a `Kokkos::OpenMP` instance of exactly its count,
  which uses that many threads whatever Kokkos started with (seen with
  `omp_get_thread_num()`). Without `-t`, `KOKKOS_NUM_THREADS`, then
  `OMP_NUM_THREADS`, as Kokkos reads them. Only an OpenMP instance
  takes a count: a Kokkos without OpenMP (Serial, or Threads and HPX,
  whose instances take their whole pool) runs on one thread, and
  refuses `-t` above 1 before the first point (`bmb_threads_can_run()`);
  `configure` defines `BMB_ONE_THREAD` for it, which the tests read
  (`bmb_one_thread`), and with which no thread variable is read: an
  `OMP_NUM_THREADS=8` set for a batch job would have asked it for 8
  threads and been refused (#415). `Kokkos::finalize()` runs at exit.
  With a TPL, `bmb_tpl_threads()` tells the library the count through
  `openblas_set_num_threads`, `MKL_Set_Num_Threads` or BLIS's
  `bli_thread_set_num_threads` (a `dim_t`), whichever it has, and
  `omp_set_num_threads`, looked up where Kokkos has no OpenMP of its own.
  `bmb_threads_can_run()` also checks `BMB_KOKKOS_NATIVE`
  (`bmb_kokkos_check_native()`): 1, 0 or empty, and 1 only where
  `BMB_KOKKOS_IMPL` is defined, else exit 1 before anything is printed.
- **Kokkos Tools.** The path watch (#370) sets Kokkos's region
  callbacks; a profiler loaded with `KOKKOS_TOOLS_LIBS` has its own set
  aside, called from the watch, and put back when it stops (#415), so
  that it sees every call. `test_bmb_path.sh` loads a counting one,
  `src/c/bmb_kokkos_tool.c`.
- **Provenance.** The version string is `Kokkos Kernels 5.3.1, Kokkos
  5.3.1, OpenMP, no TPL`: both versions, the execution space, and the
  third-party library Kokkos Kernels hands its calls to, if any:
  `TPL BLAS (OpenBLAS 0.3.26)` (#370), the library as
  `openblas_get_config()` names it, or the file `dgemm_` came from. The
  kernels are the execution space.
- **Native or TPL** (#370). Built with a TPL (`KokkosKernels_ENABLE_TPL_
  BLAS`, `_MKL`, `_ARMPL`), Kokkos Kernels hands a call to that library
  when its view types are ones the TPL takes (`gemm_tpl_spec_avail<...>`,
  decided when it compiles): measured that way, it is that library
  measured again, through the Kokkos layer. Its public API cannot send
  such a call to its own kernel instead: `BMB_KOKKOS_NATIVE=1` does
  (below), or two builds. And the build does not
  decide alone: a TPL's wrapper hands some calls back to the kernel (her
  with a row-major matrix, a complex syr with `"T"`), and gemm of one
  column is a gemv. So the path is watched, not deduced: from a point's
  start to the end of its first call outside the timing (`--verify`'s,
  else the first of the warm-up, else the one the batch is chosen by),
  Kokkos Tools' region callbacks are set. No call is added for it, which
  would warm what `-x 0` leaves cold, and a point with none of those
  (`-C -x 0 -w 0 -b N`) has no path. Kokkos Kernels opens `KokkosBlas::gemm[TPL_BLAS,
  double]` around a TPL's call and `KokkosBlas::gemm[ETI]` (or `[noETI]`)
  around its kernel; a TPL's wrapper that hands a call back opens the
  kernel's inside its own, so the innermost KokkosBlas regions say what
  ran. Each row carries the bits (`bmb_result_row_t.path`, which
  `--star` passes on with the rest), and a result says them once:
  `# path: native`, `via OpenBLAS 0.3.26`, or `native and via ...`, in
  the CSV and the JSON (`path`), and at the end of the table, whose
  header went out before any call. `bmb_report` keys a series on it, and
  names it after it ("kokkos-kernels · via OpenBLAS 0.3.26"), so that the
  two paths, and the library alone, are three series, and three
  histories (`test_report.js`).
  - **`BMB_KOKKOS_NATIVE=1`** (#380) runs Kokkos Kernels' own kernels in
    a build with a TPL, so that one build measures both. KokkosBlas's
    public functions pick the path by the views' types when they are
    compiled; the pick is the dispatch class's template parameter
    (`KokkosBlas::Impl::GEMM<..., tpl_spec_avail, eti_spec_avail>`), which
    KokkosBlas's own gemv sets to false for the calls its TPL cannot
    take. `src/c/kokkos/bmb_kokkos_native.hpp` holds a `bmb_kk::f` for
    each of the 15 `KokkosBlas::f` the layer calls: the same internal
    view types, early returns (gemm's scaling where alpha or K is 0, its
    GEMV for one column) and dispatch class, `tpl_spec_avail` false,
    `eti_spec_avail` as KokkosBlas computes it, so the library's compiled
    kernel is still the one run. `BMB_KK(f, ...)` picks one or the other
    on the variable, read once as Kokkos starts. `Impl` is not Kokkos
    Kernels' public interface and may change in any release: `configure`
    compiles the header against the Kokkos Kernels it found, every call
    it makes, and defines `BMB_KOKKOS_IMPL` where it compiles; elsewhere
    the build goes on without it and the variable is refused, exit 1.
    The variable is recorded with the run (`# environment:`), and the
    path says `native`. Measured once (2026-12-09, the laptop on
    battery), dgemm 1024 ran at 2.27 and 15.3 GFLOP/s on 1 and 4 threads
    forced native in the build with OpenBLAS as TPL, 2.22 and 15.2 in
    the build without a TPL: the same kernels; the TPL gave 20.9 and 81.
    Watching the paths showed three routines Kokkos Kernels 5.3.1 never
    hands to its TPL, whatever the build: swap and rot, whose TPL is
    declared for views of `HostSpace` where KokkosBlas passes views of the
    execution space, and iamax, declared for an `unsigned long` index
    where KokkosBlas passes an `int64_t` (kokkos/kokkos-kernels#3435,
    reported from here). Others go back to the kernel when the program
    runs, by design: axpby, which the TPL hands on as an axpy only where
    beta is 1 (the benchmark's is 0.25, so always native); and, row-major,
    syr, syr2, her, her2 and gerc, which it hands on only for a
    `LayoutLeft` matrix. Every other routine and order goes to the TPL
    (`# path:`, every benchmark in both orders, 2026-12-10, #414).
  - Building Kokkos Kernels with a TPL: `-DKokkosKernels_ENABLE_TPL_BLAS=
    ON -DBLAS_LIBRARIES=openblas -DBLAS_LIBRARY_DIRS=<dir>` (a name, not
    a path). Without a Fortran compiler, `-DF77_BLAS_MANGLE="(name,NAME)
    name ## _"`, which CMake otherwise works out by compiling Fortran;
    `-DKokkosKernels_ENABLE_TPL_LAPACK=OFF`. Its complex rot calls
    `crot_` and `zrot_`, which are LAPACK's: an OpenBLAS built without
    LAPACK (`NO_LAPACK=1`) leaves them undefined, and nothing links.
  - Measured once (2026-12-08, #370) on the maintainer's laptop: an
    Intel Core Ultra 7 155U under WSL2, on mains power. Kokkos Kernels
    5.3.1 with OpenMP, without a TPL and with Ubuntu's OpenBLAS 0.3.26 as
    its TPL, against that OpenBLAS alone; one run each, `-i 5` (dgemm) or
    `-i 10`. GFLOP/s for dgemm and dgemv, GB/s for ddot and daxpy:

    | routine, size | threads | native | via OpenBLAS | OpenBLAS |
    |---|---|---|---|---|
    | dgemm 1024 | 1 | 7.7 | 59.3 | 63.2 |
    | dgemm 2048 | 4 | 21.1 | 118.2 | 114.5 |
    | dgemv 1024 | 1 | 4.3 | 13.2 | 13.8 |
    | dgemv 1024 | 4 | 10.2 | 54.6 to 57.1 | 53.7 to 58.6 |
    | ddot 100000 | 4 | 9.6 | 44.6 | 37.1 |
    | daxpy 100000 | 1 | 10.7 | 14.5 | 12.9 |

    Through the TPL, Kokkos Kernels is OpenBLAS: the two differ by no
    more than one run differs from the next (dgemv, below), at these
    sizes: the layer costs nothing measurable there. dgemv at 4 threads
    first gave 26.6 GFLOP/s through the TPL; two runs more gave 55 for
    both. Its own kernels are
    another library: dgemm reaches an eighth of OpenBLAS on one core and
    a fifth on four; level 1 and 2, a fifth (dgemv on four cores) to four
    fifths (daxpy on one).
    A result that does not say its path cannot be read.
- **Finding it.** Kokkos and Kokkos Kernels 5.x, older series refused:
  `KokkosKernels_ROOT` and `Kokkos_ROOT` (CMake's names, precious to
  `configure`, so a reconfigure keeps them), `KOKKOS_KERNELS_ROOT` and
  `KOKKOS_ROOT` (Spack's and modules'), or `--with-blas-incpath` and
  `--with-blas-libpath`. Neither ships a pkg-config file; `configure`
  reads `Kokkos_Macros.hpp` for OpenMP and links
  `-lkokkoskernels -lkokkoscontainers -lkokkoscore` with the C++ runtime,
  which a C link does not add. Ubuntu's packages are too old (Kokkos 3.7,
  Kokkos Kernels only inside Trilinos 13.2): build them with CMake, or
  `spack install kokkos-kernels +openmp`.

**GPU libraries** (cuBLAS, rocBLAS, MAGMA, KBLAS, oneMKL's GPU side) are
planned for 2.0: #87 and its sub-issues. They do not fit the CBLAS layer
every backend above shares: a handle, operands in device memory, calls
that return before the work is done. This project once squeezed cuBLAS
and rocBLAS into it and backed them out; the GPU harness (#73), which
decides what is timed, comes before any of them.

**FlexiBLAS** (#5) is a backend that is not a library: it loads one at
run time (`FLEXIBLAS=OPENBLAS-OPENMP`, `BLIS-OPENMP`, `NETLIB`; `flexiblas
list` names them), so one build measures several. Three things follow:

- **The provenance is read at run time.** `bmb_build_backend()` returns
  `flexiblas/<the loaded library>` in lower case, and
  `bmb_build_blas_version()` FlexiBLAS's version and that library's name,
  from `flexiblas_current_backend()` and `flexiblas_get_version()`. The
  backend is part of the report's series key, so two runs of one binary
  under two libraries are two series, with no change to the report; a
  build-time name would have merged them, keeping the fastest of each
  point across libraries.
- **Threads** are set with `flexiblas_set_num_threads()`, which passes
  the count on. FlexiBLAS has no variable of its own, so the ones read
  without `-t` are those of the loaded library, chosen at run time by its
  name (`bmb_thread_env_vars()` in `bmb_threads.c`); none for Netlib.
  `test_bmb_threads_env.sh` reads the name from `--version` the same way.
- **Where to get it.** Fedora packages it as its default BLAS
  (`flexiblas-devel` and one package per library); Debian and Ubuntu do
  not, so its CI job runs in a Fedora container, once per library from
  the same build. Its headers live in a `flexiblas/` subdirectory;
  `FLEXIBLAS_ROOT`/`_INCDIR`/`_LIBDIR` work like the other backends'.
  Building FlexiBLAS itself needs a Fortran compiler and CMake.

**NVPL and ArmPL install from real, public, non-interactive apt repos** —
neither needs a login or EULA click-through. If either CI job starts
failing after an upstream version bump, don't assume it's permanently
broken; re-discover the current layout (see below) and fix the probe in
`configure.ac`:

- NVPL's `libnvpl-blas-dev` puts its CBLAS-compatible header at
  `/usr/include/nvpl_compat/cblas.h` (not the default include path) and
  links as `-lnvpl_blas_lp64_gomp`/`-lnvpl_blas_lp64_seq` (+
  `-lnvpl_blas_core`). The installer URL is version-pinned (no stable
  "latest" alias exists) — bump it in the CI job when
  [nvpl-downloads](https://developer.nvidia.com/nvpl-downloads) moves on.
- ArmPL's apt package (`arm-performance-libraries`) installs to a fixed
  `/opt/arm/arm-performance-libraries/{include,lib}` prefix. (The docs
  describe a different, version-numbered `/opt/arm/armpl_<version>_gcc/`
  layout used by the manual tarball installer — that's kept as a fallback
  probe, but the apt package doesn't use it.)
- To re-discover either layout: add a throwaway debug step to the CI job
  (`find /opt/arm`, or `dpkg -L <package> | grep cblas.h`) and read the
  log — don't trust vendor docs over the actual installed files.

## Finding a BLAS that isn't in /usr

Clusters expose BLAS through modules, not distro packages, so `configure`
probes, for the selected backend (plus generic `BLAS_*`/`CBLAS_*`):

- the install prefix, as `<PKG>_ROOT`, `<PKG>_DIR` or `<PKG>_HOME` — three
  names because module files are not consistent about it, and a benchmark
  that cannot find the library it was asked for is no use;
- the directories directly, as `<PKG>_INCDIR`/`<PKG>_INC` and
  `<PKG>_LIBDIR`/`<PKG>_LIB`.

That lives in the `BMB_ENV_HINTS`/`BMB_ENV_PREFIX_HINT`/`BMB_ADD_INCDIR`/
`BMB_ADD_LIBDIR` macros at the top of `configure.ac`.
`--with-blas-incpath`/`--with-blas-libpath` do the same thing explicitly,
and win over both (`BMB_USER_PATHS`, below).

Two things to preserve when touching that code:

- Paths are *prepended*, so whatever is added last wins. In each backend
  the order is: the hardcoded distro probe, then the module's variables,
  then `BMB_USER_PATHS` (`--with-blas-incpath`/`--with-blas-libpath`),
  so a loaded module beats a system-wide install, and the command line
  beats both. The options used to be applied as they were read, before
  the probes, and a library named on the command line linked the
  system's instead (#58); `tests/test_configure_paths.sh` checks the
  order. Within `BMB_ENV_HINTS` the prefixes are applied least-specific
  first, so `_ROOT` beats `_DIR` beats `_HOME`.
- Anything derived from a prefix variable must be guarded on that variable
  being non-empty — which is what `BMB_ENV_PREFIX_HINT` is for.
  `"$FOO_ROOT/lib"` with `FOO_ROOT` unset collapses to `/lib`, which
  exists — and would silently land in `-L`/`-rpath`.

When touching `configure.ac`'s backend-selection logic, don't let checks for
one backend leak into another: e.g. `AC_CHECK_LIB([openblas],
[openblas_set_num_threads])` must only run when OpenBLAS is actually the
library that got linked (see the `auto` case, which branches on
`$ac_cv_search_cblas_dgemm` for exactly this reason) — otherwise a system
that happens to have multiple BLAS libraries installed will `AC_DEFINE` a
`HAVE_*_SET_NUM_THREADS` macro for a library that isn't actually in `LIBS`,
and the link will fail with an undefined reference.

If you add another backend, do it fully — `configure.ac` detection, the
thread-count API in `bmb_threads.c` if it has one, a CI job, and its
Spack provider in `BACKENDS` ([packaging](packaging.md)) — rather
than a partial `--with-blas-backend=X` case that fails at compile or link
time. Leaving a backend entirely unimplemented is fine; leaving it
half-done is not.
