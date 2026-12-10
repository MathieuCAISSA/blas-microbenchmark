dnl Process this file with autoconf to produce a configure script.

AC_PREREQ([2.69])
AC_INIT([blas-microbenchmark], [1.12.0-dev], [mathieu.caissa@asplus.fr])
AC_CONFIG_SRCDIR([src/c/common/bmb_options.c])
AC_CONFIG_AUX_DIR([build-aux])
AC_CONFIG_MACRO_DIR([m4])
AC_CONFIG_HEADERS([config.h])
AM_INIT_AUTOMAKE([foreign subdir-objects tar-ustar -Wall])

dnl -----------------------------------------------------------------------
dnl Compiler
dnl -----------------------------------------------------------------------
AC_PROG_CC
dnl C++ only for the Kokkos Kernels backend's layer (#367); probed always,
dnl as automake needs it for a C++ source in any conditional.
AC_PROG_CXX
AC_PROG_RANLIB
AM_PROG_AR

AS_IF([test "x$GCC" = "xyes"], [
  bmb_gcc_version=`$CC -dumpversion | cut -d. -f1`
  AS_IF([test "$bmb_gcc_version" -lt 12], [
    AC_MSG_WARN([This first implementation targets GCC >= 12; detected GCC $bmb_gcc_version. Proceeding anyway.])
  ])
], [
  AC_MSG_WARN([This first implementation targets GCC >= 12; a non-GCC compiler was detected ($CC).])
])

dnl The project holds itself to building warning-free, which is worth
dnl nothing if the warnings are never switched on. Kept out of CFLAGS so
dnl that a user-supplied CFLAGS still comes last and can override them.
AC_ARG_ENABLE([warnings],
  [AS_HELP_STRING([--disable-warnings], [do not add -Wall -Wextra to the build flags])],
  [bmb_warnings="$enableval"], [bmb_warnings=yes])
dnl Not on by default: a compiler newer than this release will eventually
dnl warn about something here, and that must not stop people building it.
dnl CI turns it on, which is what makes "builds warning-free" a fact rather
dnl than an aspiration.
AC_ARG_ENABLE([werror],
  [AS_HELP_STRING([--enable-werror], [treat compiler warnings as errors (used by CI)])],
  [bmb_werror="$enableval"], [bmb_werror=no])
BMB_WARN_CFLAGS=
AS_IF([test "x$bmb_warnings" != xno], [
  BMB_CHECK_CFLAGS([-Wall], [BMB_WARN_CFLAGS])
  BMB_CHECK_CFLAGS([-Wextra], [BMB_WARN_CFLAGS])
  AS_IF([test "x$bmb_werror" = xyes], [BMB_CHECK_CFLAGS([-Werror], [BMB_WARN_CFLAGS])])
])
AC_SUBST([BMB_WARN_CFLAGS])

dnl The operands every library is given are the same bytes whatever the
dnl build (#340). GCC and Clang fuse a*b + c into one multiply-add by
dnl default where the target has one (-march, Spack's target flags),
dnl which rounds once instead of twice and changed the fill's values: an
dnl exact 0 became 1e-17. Only the benchmarks' own code is affected; the
dnl libraries they time are built on their own.
BMB_FP_CFLAGS=
BMB_CHECK_CFLAGS([-ffp-contract=off], [BMB_FP_CFLAGS])
AC_SUBST([BMB_FP_CFLAGS])

dnl -----------------------------------------------------------------------
dnl Search-path helpers
dnl
dnl HPC sites normally expose a BLAS install through module files that set
dnl <PKG>_ROOT / <PKG>_INCDIR / <PKG>_LIBDIR instead of installing into
dnl /usr, so honour those too: `module load openblas && ./configure` should
dnl work without hand-written CPPFLAGS/LDFLAGS. Directories are prepended,
dnl so the most specific hint must be added last to win.
dnl -----------------------------------------------------------------------
AC_DEFUN([BMB_ADD_INCDIR], [
  AS_IF([test -n "$1" && test -d "$1"], [
    AC_MSG_NOTICE([using include directory $1])
    CPPFLAGS="-I$1 $CPPFLAGS"
  ])
])

AC_DEFUN([BMB_ADD_LIBDIR], [
  AS_IF([test -n "$1" && test -d "$1"], [
    AC_MSG_NOTICE([using library directory $1])
    LDFLAGS="-L$1 -Wl,-rpath,$1 $LDFLAGS"
  ])
])

dnl BMB_ENV_HINTS(VARPREFIX): pick up $VARPREFIX_ROOT, $VARPREFIX_DIR,
dnl $VARPREFIX_HOME, $VARPREFIX_INC, $VARPREFIX_INCDIR, $VARPREFIX_LIB and
dnl $VARPREFIX_LIBDIR.
dnl
dnl _DIR and _HOME are there because module files are not consistent about
dnl this: plenty of sites name the install prefix one of those instead of
dnl _ROOT, and a benchmark that cannot find the library it was asked for is
dnl no use.
dnl
dnl The prefix-derived paths are guarded on the variable being set: an
dnl unset one would otherwise make "$FOO_ROOT/lib" collapse to "/lib",
dnl which exists and would wrongly end up in -L/-rpath.
AC_DEFUN([BMB_ENV_PREFIX_HINT], [
  AS_IF([test -n "$1"], [
    BMB_ADD_INCDIR([$1/include])
    BMB_ADD_LIBDIR([$1/lib64])
    BMB_ADD_LIBDIR([$1/lib])
  ])
])

AC_DEFUN([BMB_ENV_HINTS], [
  dnl Least specific first: everything here is prepended, so the last one
  dnl applied wins.
  BMB_ENV_PREFIX_HINT([[$]$1[_HOME]])
  BMB_ENV_PREFIX_HINT([[$]$1[_DIR]])
  BMB_ENV_PREFIX_HINT([[$]$1[_ROOT]])
  BMB_ADD_INCDIR([[$]$1[_INC]])
  BMB_ADD_INCDIR([[$]$1[_INCDIR]])
  BMB_ADD_LIBDIR([[$]$1[_LIB]])
  BMB_ADD_LIBDIR([[$]$1[_LIBDIR]])
])

dnl BMB_CHECK_BLAS_VERSION_API(LIBRARY)
dnl
dnl Probes the call a library makes its own version string available
dnl through. A results file saying "openblas" does not distinguish 0.3.20
dnl from 0.3.29, and those do not perform alike; this is what lets it say
dnl which build produced the numbers. Both checks pass an explicit
dnl action-if-found so that AC_CHECK_LIB does not append the library to
dnl LIBS a second time.
AC_DEFUN([BMB_CHECK_BLAS_VERSION_API], [
  AS_CASE([$1],
    [openblas], [
      AC_CHECK_LIB([openblas], [openblas_get_config],
        [AC_DEFINE([HAVE_OPENBLAS_GET_CONFIG], [1],
          [Define if openblas_get_config() is available.])])
    ],
    [blis], [
      AC_CHECK_LIB([blis], [bli_info_get_version_str],
        [AC_DEFINE([HAVE_BLI_INFO_GET_VERSION_STR], [1],
          [Define if bli_info_get_version_str() is available.])])
    ])
])

dnl -----------------------------------------------------------------------
dnl BLAS implementation selection
dnl -----------------------------------------------------------------------
dnl Kept for later, not applied here: each backend below applies them
dnl last, after its probe of a distribution's install and its module
dnl variables (BMB_USER_PATHS), so that the most specific choice, the
dnl one given on the command line, comes first in the search (#58).
AC_ARG_WITH([blas-incpath],
  [AS_HELP_STRING([--with-blas-incpath=DIR],
    [directory containing the BLAS headers (cblas.h), if not on the default path])],
  [bmb_blas_incpath="$withval"],
  [bmb_blas_incpath=])

AC_ARG_WITH([blas-libpath],
  [AS_HELP_STRING([--with-blas-libpath=DIR],
    [directory containing the BLAS library to link against])],
  [bmb_blas_libpath="$withval"],
  [bmb_blas_libpath=])

AC_DEFUN([BMB_USER_PATHS], [
  BMB_ADD_INCDIR([$bmb_blas_incpath])
  BMB_ADD_LIBDIR([$bmb_blas_libpath])
])

AC_ARG_WITH([blas-backend],
  [AS_HELP_STRING([--with-blas-backend=auto|openblas|blis|aocl|netlib|nvpl|armpl|flexiblas|mkl|kokkos-kernels],
    [BLAS backend to build against (default: auto, i.e. search for any CBLAS-compatible library on the default paths)])],
  [bmb_blas_backend="$withval"],
  [bmb_blas_backend=auto])

AS_CASE(["$bmb_blas_backend"],
  [auto|openblas|blis|aocl|netlib|nvpl|armpl|flexiblas|mkl|kokkos-kernels], [],
  [AC_MSG_ERROR([--with-blas-backend must be one of: auto, openblas, blis, aocl, netlib, nvpl, armpl, flexiblas, mkl, kokkos-kernels (got '$bmb_blas_backend')])])

dnl ILP64 (#172): the library's interface with 64-bit integers, for a
dnl vector or a leading dimension past 2^31. OpenBLAS's (built with
dnl INTERFACE64=1: Debian's libopenblas64, Spack's openblas +ilp64) and
dnl MKL's are supported; the others are refused rather than built against
dnl an interface the benchmarks would pass the wrong integers to.
AC_ARG_ENABLE([ilp64],
  [AS_HELP_STRING([--enable-ilp64],
    [use the BLAS library's 64-bit integer interface (ILP64): OpenBLAS's or MKL's (default: no)])],
  [bmb_ilp64="$enableval"],
  [bmb_ilp64=no])
AS_CASE(["$bmb_ilp64"], [yes|no], [],
  [AC_MSG_ERROR([--enable-ilp64 takes no value (got '$bmb_ilp64')])])
AS_IF([test "x$bmb_ilp64" = xyes], [
  AS_CASE(["$bmb_blas_backend"],
    [openblas|mkl], [AC_DEFINE([BMB_ILP64], [1], [Define for the BLAS library's 64-bit integer interface (ILP64).])],
    [AC_MSG_ERROR([--enable-ilp64 is for --with-blas-backend=openblas or mkl, whose 64-bit integer interfaces the benchmarks support (got '$bmb_blas_backend')])])
  bmb_int_bits=64
], [bmb_int_bits=32])
AC_DEFINE_UNQUOTED([BMB_BLAS_INT_BITS], [$bmb_int_bits],
  [The width of the integers the BLAS library takes: 64 under --enable-ilp64, 32 otherwise.])

dnl Kokkos Kernels' install prefixes (#367), CMake's names: precious, so
dnl that a reconfigure, by hand or by make, keeps them, and --help says so.
AC_ARG_VAR([KokkosKernels_ROOT], [Kokkos Kernels' install prefix, for --with-blas-backend=kokkos-kernels])
AC_ARG_VAR([Kokkos_ROOT], [Kokkos's install prefix, for --with-blas-backend=kokkos-kernels])

dnl Generic hints, applied whatever the backend. Backend-specific ones are
dnl applied inside each case below, so they take priority over these.
BMB_ENV_HINTS([CBLAS])
BMB_ENV_HINTS([BLAS])

AS_CASE(["$bmb_blas_backend"],

  [openblas], [
    AS_IF([test "x$bmb_ilp64" = xyes], [
      dnl Debian and Ubuntu's libopenblas64-*-dev: its own include and
      dnl library directories, a variant each, as BLIS has (below);
      dnl -isystem so that the 32-bit cblas.h, if installed too, is not
      dnl the one found.
      for bmb_variant in pthread openmp serial; do
        for bmb_dir in /usr/include/*/openblas64-$bmb_variant; do
          if test -f "$bmb_dir/cblas.h"; then
            AC_MSG_NOTICE([found OpenBLAS's ILP64 headers ($bmb_variant) in $bmb_dir])
            CPPFLAGS="-isystem $bmb_dir $CPPFLAGS"
            bmb_ob64_libdir=`AS_ECHO(["$bmb_dir"]) | sed 's|/include/|/lib/|'`
            LDFLAGS="-L$bmb_ob64_libdir -Wl,-rpath,$bmb_ob64_libdir $LDFLAGS"
            break 2
          fi
        done
      done
    ])
    BMB_ENV_HINTS([OPENBLAS])
    BMB_USER_PATHS
    AC_CHECK_HEADERS([cblas.h], [], [
      AC_MSG_ERROR([cblas.h not found. Install libopenblas-dev, load your OpenBLAS module (OPENBLAS_ROOT/OPENBLAS_INCDIR are picked up automatically), or pass --with-blas-incpath/CPPFLAGS.])
    ])
    AS_IF([test "x$bmb_ilp64" = xyes], [
      dnl libopenblas64 on Debian, libopenblas from a +ilp64 build; its
      dnl cblas.h must take 64-bit integers, or it is not the ILP64 one.
      AC_SEARCH_LIBS([cblas_dgemm], [openblas64 openblas], [], [
        AC_MSG_ERROR([OpenBLAS's ILP64 library not found (cblas_dgemm unresolved). Install libopenblas64-pthread-dev, load an OpenBLAS module built with INTERFACE64=1, or pass --with-blas-incpath/--with-blas-libpath.])
      ])
      AC_MSG_CHECKING([whether OpenBLAS's cblas.h takes 64-bit integers])
      AC_COMPILE_IFELSE([AC_LANG_PROGRAM([[#include <cblas.h>]],
          [[static char ilp64[sizeof(blasint) == 8 ? 1 : -1]; (void) ilp64;]])],
        [AC_MSG_RESULT([yes])],
        [AC_MSG_RESULT([no])
         AC_MSG_ERROR([this OpenBLAS's cblas.h takes 32-bit integers: --enable-ilp64 needs the ILP64 build (libopenblas64, or INTERFACE64=1)])])
      AC_CHECK_FUNCS([openblas_set_num_threads openblas_get_config])
    ], [
      AC_SEARCH_LIBS([cblas_dgemm], [openblas], [], [
        AC_MSG_ERROR([libopenblas not found (cblas_dgemm unresolved). Install libopenblas-dev, load your OpenBLAS module (OPENBLAS_ROOT/OPENBLAS_LIBDIR are picked up automatically), or pass --with-blas-libpath/LDFLAGS.])
      ])
      AC_CHECK_LIB([openblas], [openblas_set_num_threads],
        [AC_DEFINE([HAVE_OPENBLAS_SET_NUM_THREADS], [1],
          [Define if openblas_set_num_threads() is available.])])
      BMB_CHECK_BLAS_VERSION_API([openblas])
    ])
  ],

  [blis], [
    dnl BLIS installs its cblas.h under a variant-specific, non-default
    dnl directory (e.g. /usr/include/x86_64-linux-gnu/blis-openmp on
    dnl Debian/Ubuntu's libblis-openmp-dev), so probe common locations
    dnl before falling back to the default search path.
    bmb_blis_dir=
    bmb_blis_variant=
    for bmb_variant in openmp pthread serial; do
      for bmb_dir in /usr/include/*/blis-$bmb_variant /usr/local/include/blis-$bmb_variant; do
        if test -f "$bmb_dir/cblas.h"; then
          bmb_blis_dir="$bmb_dir"
          bmb_blis_variant="$bmb_variant"
          break 2
        fi
      done
    done
    AS_IF([test -n "$bmb_blis_dir"], [
      AC_MSG_NOTICE([found BLIS ($bmb_blis_variant) headers in $bmb_blis_dir])
      dnl -isystem, not -I: BLIS's cblas.h defines static helpers that most
      dnl translation units never call, so -Wunused-function fires twice for
      dnl every benchmark. Those warnings belong to BLIS, and we build with
      dnl -Werror in CI. Hint directories are still added with -I and are
      dnl searched first, so a loaded module keeps winning over this probe.
      CPPFLAGS="-isystem $bmb_blis_dir $CPPFLAGS"
      bmb_blis_libdir=`AS_ECHO(["$bmb_blis_dir"]) | sed 's|/include/|/lib/|'`
      LDFLAGS="-L$bmb_blis_libdir -Wl,-rpath,$bmb_blis_libdir $LDFLAGS"
    ])
    dnl Applied after the distro probe so a loaded module wins over a
    dnl system-wide install.
    BMB_ENV_HINTS([BLIS])
    BMB_USER_PATHS
    AC_CHECK_HEADERS([cblas.h], [], [
      AC_MSG_ERROR([BLIS's cblas.h not found. Install libblis-openmp-dev (Debian/Ubuntu), load your BLIS module (BLIS_ROOT/BLIS_INCDIR are picked up automatically), or pass --with-blas-incpath/CPPFLAGS.])
    ])
    AC_SEARCH_LIBS([cblas_dgemm], [blis], [], [
      AC_MSG_ERROR([libblis not found (cblas_dgemm unresolved). Install libblis-openmp-dev, load your BLIS module (BLIS_ROOT/BLIS_LIBDIR are picked up automatically), or pass --with-blas-libpath/LDFLAGS.])
    ])
    AS_IF([test "x$bmb_blis_variant" = xpthread], [LIBS="-lpthread $LIBS"])
    AC_CHECK_LIB([blis], [bli_thread_set_num_threads],
      [AC_DEFINE([HAVE_BLI_THREAD_SET_NUM_THREADS], [1],
        [Define if bli_thread_set_num_threads() is available.])],
      [AC_MSG_WARN([bli_thread_set_num_threads not found in libblis; --thread-count/BLIS_NUM_THREADS will have no effect.])])
    BMB_CHECK_BLAS_VERSION_API([blis])
  ],

  [aocl], [
    dnl AMD's fork of BLIS (AOCL-BLAS), with BLIS's interface: cblas.h,
    dnl bli_thread_set_num_threads(), bli_info_get_version_str(). Its
    dnl threaded library is libblis-mt; its libblis is the single-threaded
    dnl build, which would ignore -t, so it is only taken when there is no
    dnl other, with a warning. No distribution packages it: it comes from
    dnl AMD's installer, a module (AOCL_ROOT, or AMDBLIS_ROOT from Spack's
    dnl amdblis) or the command line. A source build installs its headers
    dnl in include/blis, AMD's packages in include. -isystem, as for BLIS:
    dnl its cblas.h has BLIS's unused static helpers.
    for bmb_var in AMDBLIS AOCL; do
      eval "bmb_root=\$${bmb_var}_ROOT"
      AS_IF([test -n "$bmb_root" && test -f "$bmb_root/include/blis/cblas.h"], [
        AC_MSG_NOTICE([using include directory $bmb_root/include/blis])
        CPPFLAGS="-isystem $bmb_root/include/blis $CPPFLAGS"
      ])
    done
    BMB_ENV_HINTS([AMDBLIS])
    BMB_ENV_HINTS([AOCL])
    BMB_USER_PATHS
    AC_CHECK_HEADERS([cblas.h], [], [
      AC_MSG_ERROR([AOCL-BLAS's cblas.h not found. Load your AOCL module (AOCL_ROOT/AOCL_INCDIR are picked up automatically), or pass --with-blas-incpath/CPPFLAGS.])
    ])
    AC_SEARCH_LIBS([cblas_dgemm], [blis-mt blis], [], [
      AC_MSG_ERROR([AOCL-BLAS not found (cblas_dgemm unresolved with -lblis-mt or -lblis). Load your AOCL module (AOCL_ROOT/AOCL_LIBDIR are picked up automatically), or pass --with-blas-libpath/LDFLAGS.])
    ])
    AS_CASE(["$ac_cv_search_cblas_dgemm"],
      [*-lblis-mt*], [],
      [AC_MSG_WARN([only AOCL-BLAS's single-threaded libblis was found, not libblis-mt: -t will have no effect.])])
    dnl Against the library just linked, whichever it was.
    AC_CHECK_FUNCS([bli_thread_set_num_threads bli_info_get_version_str])
  ],

  [netlib], [
    dnl Netlib reference BLAS is a Fortran library. Some distributions also
    dnl package a CBLAS layer inside it (Debian/Ubuntu do, declared by
    dnl cblas-netlib.h rather than the usual cblas.h), but plenty of netlib
    dnl builds -- source builds, cluster modules -- have none, so the
    dnl benchmarks get their cblas_* entry points from src/c/netlib instead,
    dnl which forwards to the Fortran symbols. One code path, works either
    dnl way; see doc/dev/backends.md.
    dnl
    dnl The library itself needs care: on Debian/Ubuntu plain -lblas goes
    dnl through update-alternatives and usually lands on OpenBLAS, so look
    dnl for the reference build's own directory first.
    bmb_netlib_libdir=
    for bmb_dir in /usr/lib/*/blas /usr/lib64/blas /usr/lib/blas /usr/local/lib/blas; do
      if test -f "$bmb_dir/libblas.so" || test -f "$bmb_dir/libblas.a"; then
        bmb_netlib_libdir="$bmb_dir"
        break
      fi
    done
    AS_IF([test -n "$bmb_netlib_libdir"], [
      AC_MSG_NOTICE([found netlib reference BLAS in $bmb_netlib_libdir])
      BMB_ADD_LIBDIR([$bmb_netlib_libdir])
    ])
    BMB_ENV_HINTS([NETLIB])
    BMB_USER_PATHS
    dnl Only the Fortran ABI is required: the CBLAS side is ours.
    dnl
    dnl A shared libblas.so pulls in its own Fortran runtime, but a static
    dnl libblas.a does not: it leaves xerbla's _gfortran_* symbols for us to
    dnl resolve, which is exactly what cluster modules tend to ship. So try
    dnl the plain link first and retry with -lgfortran before giving up,
    dnl rather than always requiring a Fortran runtime to be installed.
    AC_SEARCH_LIBS([dgemm_], [blas refblas], [], [
      AC_MSG_NOTICE([retrying with the Fortran runtime (-lgfortran)])
      AS_UNSET([ac_cv_search_dgemm_])
      AC_SEARCH_LIBS([dgemm_], [blas refblas],
        [LIBS="$LIBS -lgfortran"],
        [AC_MSG_ERROR([Netlib BLAS not found (dgemm_ unresolved). Install libblas-dev, load your netlib module (NETLIB_ROOT/NETLIB_LIBDIR and BLAS_ROOT/BLAS_LIBDIR are picked up automatically), or pass --with-blas-libpath/LDFLAGS.])],
        [-lgfortran])
    ])
    dnl Reference BLAS has no runtime thread control and no thread-count
    dnl environment variable of its own; make that explicit so bmb_threads.c
    dnl doesn't fall through to the generic OpenMP path, which would have no
    dnl effect on it anyway.
    AC_DEFINE([BMB_NO_THREAD_CONTROL], [1],
      [Define if the selected BLAS backend has no runtime thread-count API.])
  ],

  [nvpl], [
    dnl aarch64-only (NVIDIA Grace / Arm CPUs). libnvpl-blas-dev's
    dnl CBLAS-compatible header lives under nvpl_compat/ (a plain
    dnl /usr/include subdirectory, not on the default search path); the
    dnl libraries themselves install to the standard multiarch libdir.
    for bmb_dir in /usr/include/nvpl_compat /usr/include/*/nvpl_compat; do
      if test -f "$bmb_dir/cblas.h"; then
        CPPFLAGS="-I$bmb_dir $CPPFLAGS"
        break
      fi
    done
    BMB_ENV_HINTS([NVPL])
    AS_IF([test -n "$NVPL_ROOT"], [BMB_ADD_INCDIR([$NVPL_ROOT/include/nvpl_compat])])
    BMB_USER_PATHS
    AC_CHECK_HEADERS([cblas.h], [], [
      AC_MSG_ERROR([NVPL's cblas.h not found. Install libnvpl-blas-dev (https://developer.nvidia.com/nvpl), load your NVPL module (NVPL_ROOT/NVPL_INCDIR are picked up automatically), or pass --with-blas-incpath/CPPFLAGS.])
    ])
    AC_SEARCH_LIBS([cblas_dgemm], [nvpl_blas_lp64_gomp nvpl_blas_lp64_seq], [], [
      AC_MSG_ERROR([NVPL BLAS not found (cblas_dgemm unresolved); install libnvpl-blas0/libnvpl-blas-dev or pass --with-blas-libpath/LDFLAGS/LIBS.])
    ])
    dnl Not always auto-pulled in as a DT_NEEDED dependency; safe to add
    dnl even when already linked transitively.
    LIBS="-lnvpl_blas_core $LIBS"
  ],

  [armpl], [
    dnl aarch64-only (Arm servers). The apt package (arm-performance-libraries)
    dnl installs to the fixed /opt/arm/arm-performance-libraries/ prefix;
    dnl older/manual tarball installs use a version-specific
    dnl /opt/arm/armpl_<version>_gcc/ prefix instead. Neither is a
    dnl standard system search path.
    bmb_armpl_dir=
    for bmb_dir in /opt/arm/arm-performance-libraries/include /opt/arm/armpl_*/include /opt/arm/armpl_*_gcc/include; do
      if test -f "$bmb_dir/armpl.h"; then
        bmb_armpl_dir="$bmb_dir"
        break
      fi
    done
    AS_IF([test -n "$bmb_armpl_dir"], [
      AC_MSG_NOTICE([found ArmPL headers in $bmb_armpl_dir])
      CPPFLAGS="-I$bmb_armpl_dir $CPPFLAGS"
      bmb_armpl_libdir=`AS_ECHO(["$bmb_armpl_dir"]) | sed 's|/include$|/lib|'`
      LDFLAGS="-L$bmb_armpl_libdir -Wl,-rpath,$bmb_armpl_libdir $LDFLAGS"
    ])
    BMB_ENV_HINTS([ARMPL])
    AS_IF([test -n "$ARMPL_DIR"], [
      BMB_ADD_INCDIR([$ARMPL_DIR/include])
      BMB_ADD_LIBDIR([$ARMPL_DIR/lib])
    ])
    BMB_USER_PATHS
    AC_CHECK_HEADERS([cblas.h], [], [
      AC_MSG_ERROR([ArmPL's cblas.h not found. Install arm-performance-libraries (https://developer.arm.com/tools-and-software/arm-performance-libraries), load your ArmPL module (ARMPL_ROOT/ARMPL_DIR/ARMPL_INCDIR are picked up automatically), or pass --with-blas-incpath/CPPFLAGS.])
    ])
    AC_SEARCH_LIBS([cblas_dgemm], [armpl armpl_lp64 armpl_lp64_mp], [], [
      AC_MSG_ERROR([ArmPL not found (cblas_dgemm unresolved); install arm-performance-libraries or pass --with-blas-libpath/LDFLAGS/LIBS.])
    ])
  ],

  [flexiblas], [
    dnl FlexiBLAS loads the BLAS library at run time (FLEXIBLAS=OPENBLAS,
    dnl BLIS, NETLIB, ...), so one build measures several libraries. Its
    dnl headers live in a flexiblas/ subdirectory (Fedora's
    dnl flexiblas-devel, Spack, EasyBuild); Debian and Ubuntu do not
    dnl package it. The library it loaded is read at run time, not here:
    dnl see bmb_build.c and bmb_threads.c.
    for bmb_dir in /usr/include/flexiblas /usr/local/include/flexiblas; do
      if test -f "$bmb_dir/cblas.h"; then
        CPPFLAGS="-isystem $bmb_dir $CPPFLAGS"
        break
      fi
    done
    BMB_ENV_HINTS([FLEXIBLAS])
    AS_IF([test -n "$FLEXIBLAS_ROOT"], [BMB_ADD_INCDIR([$FLEXIBLAS_ROOT/include/flexiblas])])
    BMB_USER_PATHS
    AC_CHECK_HEADERS([cblas.h], [], [
      AC_MSG_ERROR([FlexiBLAS's cblas.h not found. Install flexiblas-devel (Fedora), load your FlexiBLAS module (FLEXIBLAS_ROOT/FLEXIBLAS_INCDIR are picked up automatically), or pass --with-blas-incpath/CPPFLAGS.])
    ])
    AC_SEARCH_LIBS([cblas_dgemm], [flexiblas], [], [
      AC_MSG_ERROR([libflexiblas not found (cblas_dgemm unresolved). Install flexiblas-devel, load your FlexiBLAS module (FLEXIBLAS_ROOT/FLEXIBLAS_LIBDIR are picked up automatically), or pass --with-blas-libpath/LDFLAGS.])
    ])
    dnl The API that names the loaded library and sets its threads; part
    dnl of libflexiblas, or of libflexiblas_api in some builds.
    AC_SEARCH_LIBS([flexiblas_current_backend], [flexiblas_api], [], [
      AC_MSG_ERROR([flexiblas_current_backend not found: this FlexiBLAS has no API library, so the results could not name the BLAS it loaded.])
    ])
    AC_DEFINE([HAVE_FLEXIBLAS_API], [1],
      [Define when building against FlexiBLAS, whose API names the BLAS library loaded at run time.])
  ],

  [mkl], [
    dnl Intel oneAPI MKL: under /opt/intel/oneapi/mkl/latest from Intel's
    dnl repository, under $MKLROOT where setvars.sh or a module set it, in
    dnl /usr/include/mkl from Debian and Ubuntu's libmkl-dev. Its CBLAS is
    dnl in mkl_cblas.h; src/c/mkl/cblas.h includes it for the benchmarks.
    dnl Both installed, the later probe, Intel's current one, wins.
    for bmb_dir in /usr/include/mkl /opt/intel/oneapi/mkl/latest/include; do
      if test -f "$bmb_dir/mkl_cblas.h"; then
        CPPFLAGS="-I$bmb_dir $CPPFLAGS"
        bmb_mkl_libdir=`AS_ECHO(["$bmb_dir"]) | sed 's|/include$|/lib|'`
        AS_IF([test "x$bmb_dir" != x/usr/include/mkl && test -d "$bmb_mkl_libdir"],
          [LDFLAGS="-L$bmb_mkl_libdir -Wl,-rpath,$bmb_mkl_libdir $LDFLAGS"])
      fi
    done
    BMB_ENV_HINTS([MKL])
    dnl MKLROOT, without the underscore, is the variable Intel's setvars.sh
    dnl and most modules set; lib/intel64 is the layout before 2024.
    AS_IF([test -n "$MKLROOT"], [
      BMB_ADD_INCDIR([$MKLROOT/include])
      BMB_ADD_LIBDIR([$MKLROOT/lib/intel64])
      BMB_ADD_LIBDIR([$MKLROOT/lib])
    ])
    BMB_USER_PATHS
    AC_CHECK_HEADERS([mkl_cblas.h], [], [
      AC_MSG_ERROR([MKL's mkl_cblas.h not found. Install intel-oneapi-mkl-devel (Intel's apt or yum repository) or libmkl-dev (Debian/Ubuntu), source setvars.sh or load your MKL module (MKLROOT, MKL_ROOT/MKL_INCDIR are picked up automatically), or pass --with-blas-incpath/CPPFLAGS.])
    ])
    dnl The GNU OpenMP threading layer, with the LP64 interface (32-bit
    dnl integers, as CBLAS takes): what Intel's link line advisor gives for
    dnl GCC, and the OpenMP runtime GCC's -fopenmp links. mkl_rt would load
    dnl Intel's own OpenMP runtime by default, a second one in the process.
    dnl With --enable-ilp64, the ILP64 interface (libmkl_gf_ilp64), and
    dnl MKL_ILP64 for its headers, which then make MKL_INT 64-bit.
    bmb_mkl_iface=lp64
    AS_IF([test "x$bmb_ilp64" = xyes], [
      bmb_mkl_iface=ilp64
      CPPFLAGS="-DMKL_ILP64 $CPPFLAGS"
    ])
    bmb_save_LIBS="$LIBS"
    LIBS="-lmkl_gf_$bmb_mkl_iface -lmkl_gnu_thread -lmkl_core -lgomp -lpthread -lm -ldl $LIBS"
    AC_MSG_CHECKING([for cblas_dgemm in MKL's GNU threading layer])
    AC_LINK_IFELSE([AC_LANG_CALL([], [cblas_dgemm])],
      [AC_MSG_RESULT([yes])],
      [AC_MSG_RESULT([no])
       LIBS="$bmb_save_LIBS"
       AC_MSG_ERROR([MKL not found (cblas_dgemm unresolved with -lmkl_gf_$bmb_mkl_iface -lmkl_gnu_thread -lmkl_core). Source setvars.sh or load your MKL module (MKLROOT, MKL_ROOT/MKL_LIBDIR are picked up automatically), or pass --with-blas-libpath/LDFLAGS.])])
    AC_CHECK_FUNCS([mkl_domain_set_num_threads mkl_get_version_string])
  ],

  [kokkos-kernels], [
    dnl Kokkos Kernels 5.x (#367): BLAS as C++ templates on Kokkos views,
    dnl KokkosBlas, with no CBLAS of its own; src/c/kokkos is one over it,
    dnl compiled in C++ with what Kokkos was built with. Found through
    dnl CMake's variables (KokkosKernels_ROOT, Kokkos_ROOT), Spack's and
    dnl modules' (KOKKOS_KERNELS_ROOT, KOKKOS_ROOT), or the default paths.
    BMB_ENV_HINTS([KOKKOS])
    BMB_ENV_HINTS([KOKKOSKERNELS])
    BMB_ENV_HINTS([KOKKOS_KERNELS])
    BMB_ENV_PREFIX_HINT([$Kokkos_ROOT])
    BMB_ENV_PREFIX_HINT([$KokkosKernels_ROOT])
    BMB_USER_PATHS
    AC_LANG_PUSH([C++])
    dnl Kokkos 5 needs C++20.
    BMB_KOKKOS_CXXFLAGS=-std=c++20
    bmb_save_CXXFLAGS="$CXXFLAGS"
    CXXFLAGS="$CXXFLAGS $BMB_KOKKOS_CXXFLAGS"
    AC_CHECK_HEADERS([KokkosKernels_config.h], [], [
      AC_MSG_ERROR([Kokkos Kernels not found (KokkosKernels_config.h). Install Kokkos Kernels 5.x (spack install kokkos-kernels +openmp), load its module, or set KokkosKernels_ROOT and Kokkos_ROOT, or pass --with-blas-incpath/--with-blas-libpath.])
    ])
    AC_MSG_CHECKING([for Kokkos Kernels 5.x])
    AC_COMPILE_IFELSE([AC_LANG_PROGRAM([[#include <KokkosKernels_config.h>
#if KOKKOSKERNELS_VERSION_MAJOR < 5
#error "Kokkos Kernels older than 5"
#endif]], [])],
      [AC_MSG_RESULT([yes])],
      [AC_MSG_RESULT([no])
       AC_MSG_ERROR([this Kokkos Kernels is older than 5.x, which this backend needs (Kokkos 5, C++20)])])
    dnl Kokkos built with OpenMP needs it in every file that includes it,
    dnl and its runtime at the link.
    AC_MSG_CHECKING([whether Kokkos was built with OpenMP])
    AC_COMPILE_IFELSE([AC_LANG_PROGRAM([[#include <Kokkos_Macros.hpp>
#ifndef KOKKOS_ENABLE_OPENMP
#error "no OpenMP"
#endif]], [])],
      [AC_MSG_RESULT([yes])
       AC_OPENMP
       BMB_KOKKOS_CXXFLAGS="$BMB_KOKKOS_CXXFLAGS $OPENMP_CXXFLAGS"
       LDFLAGS="$LDFLAGS $OPENMP_CXXFLAGS"],
      [AC_MSG_RESULT([no])
       dnl Only OpenMP's instances take a thread count: without it, the
       dnl calls run on one thread, and -t above 1 is refused.
       AC_DEFINE([BMB_ONE_THREAD], [1],
         [Define when the backend runs on one thread only: a Kokkos without OpenMP.])])
    dnl The probes below need the flags; the build gets them through
    dnl AM_CXXFLAGS, so that a user's CXXFLAGS still comes last.
    CXXFLAGS="$bmb_save_CXXFLAGS $BMB_KOKKOS_CXXFLAGS"
    dnl The C benchmarks link the C++ layer: its libraries, and the C++
    dnl runtime, which a C link does not add on its own.
    AS_IF([test "x$GXX" = xyes], [bmb_cxx_runtime=-lstdc++], [bmb_cxx_runtime=-lc++])
    LIBS="-lkokkoskernels -lkokkoscontainers -lkokkoscore -ldl $bmb_cxx_runtime $LIBS"
    AC_MSG_CHECKING([for KokkosBlas::dot, linked])
    AC_LINK_IFELSE([AC_LANG_PROGRAM([[#include <Kokkos_Core.hpp>
#include <KokkosBlas1_dot.hpp>]], [[
      Kokkos::ScopeGuard guard;
      Kokkos::View<double *> x("x", 4);
      return KokkosBlas::dot(x, x) != 0.0;]])],
      [AC_MSG_RESULT([yes])],
      [AC_MSG_RESULT([no])
       AC_MSG_ERROR([Kokkos Kernels does not link (-lkokkoskernels -lkokkoscontainers -lkokkoscore). Set KokkosKernels_ROOT and Kokkos_ROOT to their install prefixes, or pass --with-blas-libpath/LDFLAGS.])])
    dnl BMB_KOKKOS_NATIVE=1 (#380) calls KokkosBlas::Impl's dispatch
    dnl classes, which are not Kokkos Kernels' public interface: the
    dnl header that does is compiled here against this Kokkos Kernels, every
    dnl call it makes. Of another shape, the build goes on without it, and
    dnl the variable is refused at run time, said so.
    AC_MSG_CHECKING([whether Kokkos Kernels' dispatch classes take tpl_spec_avail, for BMB_KOKKOS_NATIVE])
    bmb_save_CPPFLAGS="$CPPFLAGS"
    CPPFLAGS="-I$srcdir/src/c/kokkos $CPPFLAGS"
    AC_COMPILE_IFELSE([AC_LANG_PROGRAM([[#include "bmb_kokkos_native.hpp"]], [[
      using bmb_kk::Unmanaged;
      bmb_kk::Space s;
      Kokkos::View<const double *, Kokkos::LayoutLeft, Kokkos::HostSpace, Unmanaged> x;
      Kokkos::View<double *, Kokkos::LayoutLeft, Kokkos::HostSpace, Unmanaged> y;
      Kokkos::View<double **, Kokkos::LayoutLeft, Kokkos::HostSpace, Unmanaged> a;
      Kokkos::View<double **, Kokkos::LayoutRight, Kokkos::HostSpace, Unmanaged> r;
      Kokkos::View<double, Kokkos::HostSpace, Unmanaged> c(nullptr), t(nullptr);
      double z = bmb_kk::dot(s, x, x) + bmb_kk::nrm1(s, x) + bmb_kk::nrm2(s, x) + double(bmb_kk::iamax(s, x));
      bmb_kk::axpby(s, 1.0, x, 1.0, y);
      bmb_kk::scal(s, y, 1.0, y);
      bmb_kk::swap(s, y, y);
      bmb_kk::rot(s, y, y, c, t);
      bmb_kk::gemv(s, "N", 1.0, a, x, 0.0, y);
      bmb_kk::ger(s, "T", 1.0, x, x, a);
      bmb_kk::syr(s, "T", "U", 1.0, x, a);
      bmb_kk::syr2(s, "T", "U", 1.0, x, x, a);
      bmb_kk::gemm(s, "N", "N", 1.0, a, a, 0.0, a);
      bmb_kk::gemm(s, "N", "N", 1.0, r, r, 0.0, r);
      bmb_kk::trmm(s, "L", "U", "N", "N", 1.0, a, a);
      bmb_kk::trsm(s, "L", "U", "N", "N", 1.0, r, r);
      return z != 0.0;]])],
      [AC_MSG_RESULT([yes])
       AC_DEFINE([BMB_KOKKOS_IMPL], [1],
         [Define to 1 if Kokkos Kernels' dispatch classes have the shape BMB_KOKKOS_NATIVE calls.])],
      [AC_MSG_RESULT([no])
       AC_MSG_WARN([Kokkos Kernels' dispatch classes are not of the shape src/c/kokkos/bmb_kokkos_native.hpp calls: BMB_KOKKOS_NATIVE=1 will be refused.])])
    CPPFLAGS="$bmb_save_CPPFLAGS"
    AC_LANG_POP([C++])
    CXXFLAGS="$bmb_save_CXXFLAGS"
    AC_SUBST([BMB_KOKKOS_CXXFLAGS])
    dnl The routines its layer gives; the others of routines.txt are
    dnl missing, their benchmarks exit 77 before any call
    dnl (bmb_build_missing, test_helper.sh's bmb_missing).
    dnl Level 1 (#368): copy, dotu and icamax/izamax are not KokkosBlas's.
    dnl Levels 2 and 3 (#369): gemv, ger, syr, syr2 (and her, her2), gemm,
    dnl trmm and trsm are; gbmv, symv, spmv, trmv, trsv, the packed and
    dnl band ones, gemmt, symm, syrk, syr2k and their Hermitian forms not.
    bmb_given="sasum dasum scasum dzasum saxpy daxpy caxpy zaxpy saxpby daxpby caxpby zaxpby
      sdot ddot cdotc zdotc snrm2 dnrm2 scnrm2 dznrm2 sscal dscal cscal zscal sswap dswap cswap zswap
      isamax idamax srot drot
      sgemv dgemv cgemv zgemv sger dger cgeru zgeru cgerc zgerc ssyr dsyr cher zher ssyr2 dsyr2 cher2 zher2
      sgemm dgemm cgemm zgemm strmm dtrmm ctrmm ztrmm strsm dtrsm ctrsm ztrsm"
    bmb_given=`echo $bmb_given`
    bmb_missing=`awk -v given=" $bmb_given " '!/^#/ && NF && index(given, " " $1 " ") == 0 { printf " %s", $1 } END { print " " }' "$srcdir/src/c/routines.txt"`
    AC_DEFINE_UNQUOTED([BMB_BACKEND_MISSING], ["$bmb_missing"],
      [The routines of routines.txt a backend with only some of them lacks, each between spaces.])
    AC_DEFINE([BMB_BACKEND_KOKKOS_KERNELS], [1],
      [Define for the Kokkos Kernels backend, whose threads Kokkos sets.])
    dnl Its layer defines axpby, and declares it in its cblas.h; the
    dnl extensions' probes below are for a library's own header.
    AC_DEFINE([HAVE_CBLAS_AXPBY], [1],
      [Define to 1 if the CBLAS declares and defines cblas_?axpby.])
  ],

  [dnl auto: search the default paths, plus OpenBLAS's module variables
   dnl (OpenBLAS is what 'auto' prefers; use --with-blas-backend to pick
   dnl another one and get its variables honoured instead).
    BMB_ENV_HINTS([OPENBLAS])
    BMB_USER_PATHS
    AC_CHECK_HEADERS([cblas.h], [], [
      AC_MSG_ERROR([cblas.h not found. Install a CBLAS-compatible BLAS (OpenBLAS, BLIS, ...), load its module (OPENBLAS_ROOT/OPENBLAS_INCDIR, BLAS_ROOT/BLAS_INCDIR are picked up automatically), pass --with-blas-backend to pick one explicitly, or point to it with --with-blas-incpath/CPPFLAGS.])
    ])
    AC_SEARCH_LIBS([cblas_dgemm], [openblas blis cblas blas], [], [
      AC_MSG_ERROR([No BLAS library exposing the CBLAS interface (cblas_dgemm) was found. Load your BLAS module (OPENBLAS_ROOT/OPENBLAS_LIBDIR, BLAS_ROOT/BLAS_LIBDIR are picked up automatically), or pass --with-blas-backend/--with-blas-libpath/LDFLAGS/LIBS.])
    ])
    dnl 'auto' doesn't know ahead of time which backend it will find, so
    dnl only probe the thread-control API of whichever library
    dnl AC_SEARCH_LIBS actually picked for cblas_dgemm above (checking
    dnl both unconditionally would risk AC_DEFINE-ing a thread API from a
    dnl library that never ends up in LIBS, e.g. when both OpenBLAS and
    dnl BLIS happen to be installed but only one is actually linked).
    AS_CASE(["$ac_cv_search_cblas_dgemm"],
      [*-lopenblas*], [
        AC_CHECK_LIB([openblas], [openblas_set_num_threads],
          [AC_DEFINE([HAVE_OPENBLAS_SET_NUM_THREADS], [1],
            [Define if openblas_set_num_threads() is available.])])
        BMB_CHECK_BLAS_VERSION_API([openblas])
        bmb_blas_backend_name=openblas
      ],
      [*-lblis*], [
        AC_CHECK_LIB([blis], [bli_thread_set_num_threads],
          [AC_DEFINE([HAVE_BLI_THREAD_SET_NUM_THREADS], [1],
            [Define if bli_thread_set_num_threads() is available.])])
        BMB_CHECK_BLAS_VERSION_API([blis])
        bmb_blas_backend_name=blis
      ]
    )
  ]
)

dnl What the results files will say they were produced with. 'auto' is not
dnl an answer anyone can act on three months later, so it resolves to
dnl whatever AC_SEARCH_LIBS actually linked.
AS_IF([test "x$bmb_blas_backend" != xauto], [bmb_blas_backend_name="$bmb_blas_backend"])
AS_IF([test -z "$bmb_blas_backend_name"], [bmb_blas_backend_name=unknown])
AC_DEFINE_UNQUOTED([BMB_BLAS_BACKEND], ["$bmb_blas_backend_name"],
  [Name of the BLAS backend this build was configured against.])

dnl The kernels a library's dispatch chose at run time, which the results
dnl record (#162): OpenBLAS's core, BLIS's and AOCL-BLAS's configuration,
dnl MKL's code branch. Whichever the library linked has; none for Netlib,
dnl NVPL, ArmPL or FlexiBLAS, which do not say.
AS_IF([test "x$bmb_blas_backend" != xflexiblas],
  [AC_CHECK_FUNCS([openblas_get_corename bli_arch_query_id mkl_cbwr_get_auto_branch])])

dnl -----------------------------------------------------------------------
dnl Optional runtime thread-count control via OpenMP (OpenBLAS-OpenMP,
dnl NVPL, ArmPL all use omp_set_num_threads()/OMP_NUM_THREADS).
dnl -----------------------------------------------------------------------
AC_OPENMP
AS_IF([test "x$OPENMP_CFLAGS" != "x"], [
  bmb_save_CFLAGS="$CFLAGS"
  CFLAGS="$CFLAGS $OPENMP_CFLAGS"
  AC_CHECK_FUNCS([omp_set_num_threads])
  CFLAGS="$bmb_save_CFLAGS $OPENMP_CFLAGS"
  LDFLAGS="$LDFLAGS $OPENMP_CFLAGS"
])

AC_CHECK_LIB([m], [sqrt])

dnl Netlib, MKL and Kokkos Kernels have no cblas.h of their own:
dnl src/c/netlib supplies a whole cblas_* layer, src/c/kokkos one over
dnl KokkosBlas, src/c/mkl a cblas.h over MKL's mkl_cblas.h. The
dnl backend's directory must be on the include path ahead of anything
dnl else, so the benchmarks' #include <cblas.h> resolves to it.
AM_CONDITIONAL([BLAS_BACKEND_NETLIB], [test "x$bmb_blas_backend" = xnetlib])
AM_CONDITIONAL([BLAS_BACKEND_KOKKOS_KERNELS], [test "x$bmb_blas_backend" = xkokkos-kernels])
AS_CASE(["$bmb_blas_backend"],
  [netlib], [BMB_CBLAS_CPPFLAGS='-I$(top_srcdir)/src/c/netlib'],
  [kokkos-kernels], [BMB_CBLAS_CPPFLAGS='-I$(top_srcdir)/src/c/kokkos'],
  [mkl], [BMB_CBLAS_CPPFLAGS='-I$(top_srcdir)/src/c/mkl'],
  [BMB_CBLAS_CPPFLAGS=])
AC_SUBST([BMB_CBLAS_CPPFLAGS])

dnl Batched GEMM (#159): MKL's signature, which BLIS, AOCL-BLAS, NVPL and
dnl OpenBLAS (from 0.3.28, strided from 0.3.31) have too. The header has to
dnl declare it as well as the library define it: the call takes arrays,
dnl which an implicit declaration would get wrong. Netlib's and the Kokkos
dnl Kernels layer have none.
dnl Each probe stores the address through a volatile pointer, which the
dnl link has to resolve: a bare (void) &f is thrown away by the compiler,
dnl and a call declared but not defined, as Ubuntu's OpenBLAS declares
dnl cblas_sbgemm, would be found (#322).
AS_CASE(["$bmb_blas_backend"],
  [netlib|kokkos-kernels], [bmb_batch_header=],
  [mkl], [bmb_batch_header=mkl_cblas.h],
  [bmb_batch_header=cblas.h])
AS_IF([test -n "$bmb_batch_header"], [
  AC_CACHE_CHECK([for cblas_?gemm_batch], [bmb_cv_gemm_batch],
    [AC_LINK_IFELSE([AC_LANG_PROGRAM([[@%:@include <$bmb_batch_header>
void (*volatile bmb_p)(void);]],
      [[bmb_p = (void (*)(void)) &cblas_sgemm_batch; bmb_p = (void (*)(void)) &cblas_dgemm_batch;
        bmb_p = (void (*)(void)) &cblas_cgemm_batch; bmb_p = (void (*)(void)) &cblas_zgemm_batch;]])],
      [bmb_cv_gemm_batch=yes], [bmb_cv_gemm_batch=no])])
  AC_CACHE_CHECK([for cblas_?gemm_batch_strided], [bmb_cv_gemm_batch_strided],
    [AC_LINK_IFELSE([AC_LANG_PROGRAM([[@%:@include <$bmb_batch_header>
void (*volatile bmb_p)(void);]],
      [[bmb_p = (void (*)(void)) &cblas_sgemm_batch_strided; bmb_p = (void (*)(void)) &cblas_dgemm_batch_strided;
        bmb_p = (void (*)(void)) &cblas_cgemm_batch_strided; bmb_p = (void (*)(void)) &cblas_zgemm_batch_strided;]])],
      [bmb_cv_gemm_batch_strided=yes], [bmb_cv_gemm_batch_strided=no])])
  dnl Extensions of the BLAS (#171): the same header and the same rule.
  dnl axpby: OpenBLAS, MKL, BLIS, AOCL-BLAS, NVPL, ArmPL (Kokkos Kernels: its own branch); gemmt: MKL, NVPL, AOCL-BLAS, ArmPL,
  dnl BLIS, OpenBLAS once its header declares it (0.3.28 does, 0.3.26 not).
  AC_CACHE_CHECK([for cblas_?axpby], [bmb_cv_axpby],
    [AC_LINK_IFELSE([AC_LANG_PROGRAM([[@%:@include <$bmb_batch_header>
void (*volatile bmb_p)(void);]],
      [[bmb_p = (void (*)(void)) &cblas_saxpby; bmb_p = (void (*)(void)) &cblas_daxpby;
        bmb_p = (void (*)(void)) &cblas_caxpby; bmb_p = (void (*)(void)) &cblas_zaxpby;]])],
      [bmb_cv_axpby=yes], [bmb_cv_axpby=no])])
  dnl gemmtr: gemmt's name in the Reference BLAS from LAPACK 3.12, and
  dnl MKL's since it deprecated gemmt; taken where the library has it.
  AC_CACHE_CHECK([for cblas_?gemmtr], [bmb_cv_gemmtr],
    [AC_LINK_IFELSE([AC_LANG_PROGRAM([[@%:@include <$bmb_batch_header>
void (*volatile bmb_p)(void);]],
      [[bmb_p = (void (*)(void)) &cblas_sgemmtr; bmb_p = (void (*)(void)) &cblas_dgemmtr;
        bmb_p = (void (*)(void)) &cblas_cgemmtr; bmb_p = (void (*)(void)) &cblas_zgemmtr;]])],
      [bmb_cv_gemmtr=yes], [bmb_cv_gemmtr=no])])
  AC_CACHE_CHECK([for cblas_?gemmt], [bmb_cv_gemmt],
    [AC_LINK_IFELSE([AC_LANG_PROGRAM([[@%:@include <$bmb_batch_header>
void (*volatile bmb_p)(void);]],
      [[bmb_p = (void (*)(void)) &cblas_sgemmt; bmb_p = (void (*)(void)) &cblas_dgemmt;
        bmb_p = (void (*)(void)) &cblas_cgemmt; bmb_p = (void (*)(void)) &cblas_zgemmt;]])],
      [bmb_cv_gemmt=yes], [bmb_cv_gemmt=no])])
  dnl A GEMM of bfloat16 inputs into float (#322): OpenBLAS's cblas_sbgemm,
  dnl defined when it was built with BUILD_BFLOAT16 (its header declares it
  dnl either way) and ArmPL's, and MKL's cblas_gemm_bf16bf16f32, with the same
  dnl arguments.
  AC_CACHE_CHECK([for cblas_sbgemm], [bmb_cv_sbgemm],
    [AC_LINK_IFELSE([AC_LANG_PROGRAM([[@%:@include <$bmb_batch_header>
void (*volatile bmb_p)(void);]],
      [[bmb_p = (void (*)(void)) &cblas_sbgemm;]])],
      [bmb_cv_sbgemm=yes], [bmb_cv_sbgemm=no])])
  AC_CACHE_CHECK([for cblas_gemm_bf16bf16f32], [bmb_cv_gemm_bf16],
    [AC_LINK_IFELSE([AC_LANG_PROGRAM([[@%:@include <$bmb_batch_header>
void (*volatile bmb_p)(void);]],
      [[bmb_p = (void (*)(void)) &cblas_gemm_bf16bf16f32;]])],
      [bmb_cv_gemm_bf16=yes], [bmb_cv_gemm_bf16=no])])
  AS_IF([test "x$bmb_cv_gemm_bf16" = xyes],
    [AC_DEFINE([HAVE_CBLAS_GEMM_BF16BF16F32], [1],
      [Define to 1 if the CBLAS declares and defines MKL's cblas_gemm_bf16bf16f32.])])
  AS_IF([test "x$bmb_cv_sbgemm" = xyes || test "x$bmb_cv_gemm_bf16" = xyes],
    [AC_DEFINE([HAVE_CBLAS_SBGEMM], [1],
      [Define to 1 if the CBLAS has a GEMM of bfloat16 into float, cblas_sbgemm or cblas_gemm_bf16bf16f32.])])
  AS_IF([test "x$bmb_cv_axpby" = xyes],
    [AC_DEFINE([HAVE_CBLAS_AXPBY], [1],
      [Define to 1 if the CBLAS declares and defines cblas_?axpby.])])
  AS_IF([test "x$bmb_cv_gemmtr" = xyes],
    [AC_DEFINE([HAVE_CBLAS_GEMMTR], [1],
      [Define to 1 if the CBLAS declares and defines cblas_?gemmtr.])])
  AS_IF([test "x$bmb_cv_gemmt" = xyes || test "x$bmb_cv_gemmtr" = xyes],
    [AC_DEFINE([HAVE_CBLAS_GEMMT], [1],
      [Define to 1 if the CBLAS has gemmt, as cblas_?gemmt or cblas_?gemmtr.])])
  AS_IF([test "x$bmb_cv_gemm_batch" = xyes],
    [AC_DEFINE([HAVE_CBLAS_GEMM_BATCH], [1],
      [Define to 1 if the CBLAS declares and defines cblas_?gemm_batch.])])
  AS_IF([test "x$bmb_cv_gemm_batch_strided" = xyes],
    [AC_DEFINE([HAVE_CBLAS_GEMM_BATCH_STRIDED], [1],
      [Define to 1 if the CBLAS declares and defines cblas_?gemm_batch_strided.])])
])

dnl The flags the benchmarks are compiled with, which the results record
dnl (#161). On one line, since the text and the CSV write them on a
dnl comment line, and escaped for a C string; AC_DEFINE_UNQUOTED inserts
dnl the value as it is, without expanding it again.
bmb_cflags_c=$(printf '%s' "$CFLAGS" | tr '\n\r\t' '   ' | sed 's/[[\\"]]/\\&/g')
AC_DEFINE_UNQUOTED([BMB_CFLAGS], ["$bmb_cflags_c"],
  [The CFLAGS configure ended with, escaped for a C string.])

AC_CONFIG_FILES([
  Makefile
  src/Makefile
  man/Makefile
  src/c/Makefile
  src/report/Makefile
  src/suite/Makefile
  src/mcp/Makefile
  src/c/common/Makefile
  src/c/level1/Makefile
  src/c/level2/Makefile
  src/c/level3/Makefile
])

AC_OUTPUT

AC_MSG_NOTICE([])
AC_MSG_NOTICE([blas-microbenchmark $VERSION configured:])
AC_MSG_NOTICE([  CC             = $CC])
AC_MSG_NOTICE([  CFLAGS         = $CFLAGS])
AC_MSG_NOTICE([  LDFLAGS        = $LDFLAGS])
AC_MSG_NOTICE([  LIBS           = $LIBS])
AC_MSG_NOTICE([  BLAS backend   = $bmb_blas_backend])
AC_MSG_NOTICE([])
