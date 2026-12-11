# Copyright Spack Project Developers. See COPYRIGHT file for details.
#
# SPDX-License-Identifier: (Apache-2.0 OR MIT)

import json
import os
import re
import subprocess
from glob import glob

from spack_repo.builtin.build_systems.autotools import AutotoolsPackage

from spack.package import *

# The BLAS providers the benchmarks can be built against, and the
# --with-blas-backend each one takes.
BACKENDS = {
    "openblas": "openblas",
    "blis": "blis",
    "amdblis": "aocl",
    "netlib-lapack": "netlib",
    "nvpl-blas": "nvpl",
    "armpl-gcc": "armpl",
    "flexiblas": "flexiblas",
    "intel-oneapi-mkl": "mkl",
}


class BlasMicrobenchmark(AutotoolsPackage):
    """Command-line microbenchmarks for BLAS routines, in the manner of the
    OSU micro-benchmarks: one executable per routine, levels 1 to 3, with
    the same options for all of them, each result checked against a
    reference before it is timed, and a self-contained HTML report to
    compare libraries."""

    homepage = "https://mathieucaissa.github.io/blas-microbenchmark/"
    url = "https://github.com/MathieuCAISSA/blas-microbenchmark/releases/download/v1.12.1/blas-microbenchmark-1.12.1.tar.gz"
    git = "https://github.com/MathieuCAISSA/blas-microbenchmark.git"

    maintainers("MathieuCAISSA")

    license("Apache-2.0")

    version("main", branch="main")
    version("1.12.1", sha256="fdb4d3508fcb5584d35460ee0ac3ea1d9453a805360e98a93c4206ffe74ff420")
    version("1.12.0", sha256="2a2c8c4e25a0a4a49cd5ce5eec22ce9ab28cdc9c50a6c7bcb98df8a7b3b1c04b")
    version("1.11.0", sha256="1733d70ae7eedacc2d8dca5cb345a80378d66517d19bbaf36c4d23af66d5f5cb")
    version("1.10.1", sha256="e147850e2b4f9346bec3ee0a3f85fad35b40fb23635f93c36dcb8821f5f78108")
    version("1.10.0", sha256="57f1406b1e8c5b9c5fcf8c11bfb245bf843b7acf4519823019b6102919ffec23")
    version("1.9.0", sha256="e641f22a899f969f1dda7751ea5f4140a1fd391d71b6de3c564e015a867d565a")
    version("1.8.0", sha256="cd0805d152ef368ed2c4e7ae0a0669054ac11727e634145720bb0fc6371d9114")
    version("1.7.0", sha256="893ac0e1ed16c4cd06fcfbd373183d5fc32cbb98da44564e3117ebb003345173")
    version("1.6.1", sha256="786b103cf8700807575c37dfd5241c0e814381691598512510d338ad3b6a0934")
    version("1.6.0", sha256="b65544768dac5461adf6c9677ad5b128cfe492216e648c1440f9ba1ccc6b9122")
    version("1.5.0", sha256="a0f42a4c3635b960d07557ef519bfd4a2e19c5a9818196ff3dfb4b5edbb880bd")
    version("1.4.0", sha256="4731a242981cfbdb9f0e34786248ae14ca4528cf0f6410708cec980533d6da76")

    depends_on("c", type="build")

    # Kokkos Kernels' BLAS, KokkosBlas, in place of a BLAS library (#372):
    # its own kernels, or those of the library its TPL hands the calls to
    # (^kokkos-kernels +blas, +mkl or +armpl), which each result says
    # (# path:, #370). Kokkos Kernels provides no blas, so it is a variant.
    # Sticky: +kokkos only when asked for. Without it, a spec naming a
    # BLAS (^blis) could be met by Kokkos Kernels' TPL instead, which asks
    # nothing of the library (no +cblas), and the concretizer took that.
    variant(
        "kokkos",
        default=False,
        sticky=True,
        description="Measure Kokkos Kernels' BLAS (KokkosBlas, on the CPU) instead of a BLAS library",
    )
    depends_on("blas", when="~kokkos")
    depends_on("cxx", type="build", when="+kokkos")
    # Shared, both: configure links -lkokkoscore beside libkokkoskernels,
    # and a static Kokkos would then be in the program twice, its state
    # with it.
    depends_on("kokkos-kernels@5: +shared", when="+kokkos")
    depends_on("kokkos +shared", when="+kokkos")
    conflicts("+kokkos", when="@:1.11", msg="the Kokkos Kernels backend is new in 1.12.0")
    # The calls run on the host: OpenMP, or Serial on one thread. The GPU
    # backends are #84.
    requires(
        "^kokkos +openmp",
        "^kokkos +serial",
        policy="any_of",
        when="+kokkos",
        msg="Kokkos Kernels is measured on the CPU: Kokkos +openmp or +serial",
    )
    conflicts("^kokkos +cuda", when="+kokkos", msg="Kokkos Kernels is measured on the CPU (#84)")
    conflicts("^kokkos +rocm", when="+kokkos", msg="Kokkos Kernels is measured on the CPU (#84)")
    # bmb_mcp, the MCP server agents use, is Python 3, standard library only.
    depends_on("python@3.6:", type="run", when="@1.10:")

    # A git checkout has no configure: autoreconf makes it.
    depends_on("autoconf", type="build", when="@main")
    depends_on("automake", type="build", when="@main")

    requires(
        *(f"^[virtuals=blas] {provider}" for provider in BACKENDS),
        policy="one_of",
        when="~kokkos",
        msg="blas-microbenchmark is built against one of: " + ", ".join(BACKENDS),
    )
    # The benchmarks call BLIS through its CBLAS layer.
    requires("^blis +cblas", when="^[virtuals=blas] blis")
    # configure links MKL's GNU OpenMP threading layer and its gfortran
    # interface (libmkl_gf_lp64), which these variants make the spec list.
    requires(
        "^intel-oneapi-mkl +gfortran threads=openmp", when="^[virtuals=blas] intel-oneapi-mkl"
    )
    conflicts(
        "^[virtuals=blas] intel-oneapi-mkl", when="@:1.4", msg="the MKL backend is new in 1.5.0"
    )
    # AOCL-BLAS's threaded library (libblis-mt), its CBLAS layer, and the
    # 32-bit integers CBLAS takes; without threads it would ignore -t.
    requires("^amdblis +cblas threads=openmp ~ilp64", when="^[virtuals=blas] amdblis")
    conflicts(
        "^[virtuals=blas] amdblis", when="@:1.4", msg="the AOCL-BLAS backend is new in 1.5.0"
    )

    def configure_args(self):
        if self.spec.satisfies("+kokkos"):
            return [
                "--with-blas-backend=kokkos-kernels",
                f"KokkosKernels_ROOT={self.spec['kokkos-kernels'].prefix}",
                f"Kokkos_ROOT={self.spec['kokkos'].prefix}",
            ]
        blas = self.spec["blas"]
        args = [
            f"--with-blas-backend={BACKENDS[blas.name]}",
            f"--with-blas-libpath={blas.libs.directories[0]}",
        ]
        # Netlib's BLAS has no C interface: the package brings its own,
        # over the Fortran routines, and needs no cblas.h.
        if blas.name != "netlib-lapack":
            args.append(f"--with-blas-incpath={self._cblas_dir(blas)}")
        return args

    def _cblas_dir(self, blas):
        """The directory holding the provider's cblas.h, which several of
        them install in a subdirectory (include/blis, include/flexiblas);
        MKL's, which has mkl_cblas.h instead, is the one its spec gives."""
        if blas.name == "intel-oneapi-mkl":
            return blas.headers.directories[0]
        found = find(blas.prefix.include, "cblas.h", recursive=True)
        if not found:
            raise InstallError(f"no cblas.h under {blas.prefix.include}")
        return os.path.dirname(min(found, key=len))

    def setup_run_environment(self, env: EnvironmentModifications) -> None:
        # The benchmarks install by BLAS level under libexec, not in bin.
        for level in ("level1", "level2", "level3"):
            env.prepend_path(
                "PATH", join_path(self.prefix.libexec, "blas-microbenchmark", level)
            )

    def _benchmarks(self):
        return sorted(
            glob(join_path(self.prefix.libexec, "blas-microbenchmark", "level*", "bmb_*"))
        )

    def test_version(self):
        """check the version and the BLAS backend the benchmarks report"""
        dgemm = which(
            join_path(self.prefix.libexec, "blas-microbenchmark", "level3", "bmb_dgemm"),
            required=True,
        )
        out = dgemm("--version", output=str.split, error=str.split)
        if not self.spec.satisfies("@main"):
            expected = f"blas-microbenchmark {self.spec.version}"
            assert expected in out, f"no '{expected}' in {out}"
        if self.spec.satisfies("+kokkos"):
            kk = self.spec["kokkos-kernels"].version
            expected = f"BLAS backend: kokkos-kernels (Kokkos Kernels {kk}"
            assert expected in out, f"no '{expected}' in {out}"
            return
        backend = BACKENDS[self.spec["blas"].name]
        if backend == "flexiblas":
            backend = "flexiblas/"
        assert f"BLAS backend: {backend}" in out, f"no 'BLAS backend: {backend}' in {out}"

    def test_linked_library(self):
        """check the benchmarks run the BLAS of the spec, not another one installed"""
        dgemm = join_path(self.prefix.libexec, "blas-microbenchmark", "level3", "bmb_dgemm")
        out = which("ldd", required=True)(dgemm, output=str, error=str)
        if self.spec.satisfies("+kokkos"):
            # Kokkos's core, from its prefix. Kokkos Kernels' library only
            # where it is loaded: the layer instantiates the templates it
            # calls, and a Kokkos Kernels that compiled none of them
            # (Spack's builds double alone) leaves the linker nothing to
            # take from it (--as-needed). Loaded, it is the spec's.
            self._loads_from(out, self.spec["kokkos"], ["kokkoscore"])
            self._loads_from(out, self.spec["kokkos-kernels"], ["kokkoskernels"], required=False)
            return
        blas = self.spec["blas"]
        # The provider's own libraries: MKL's list also has the compiler's
        # OpenMP runtime, which is not under its prefix.
        self._loads_from(out, blas, [
            os.path.basename(lib).split(".so")[0][3:]
            for lib in blas.libs
            if os.path.realpath(lib).startswith(os.path.realpath(blas.prefix))
        ])

    def _loads_from(self, out, dep, names, required=True):
        """each of names, a lib<name>.so in ldd's out, comes from dep's
        prefix; with required, it is there"""
        prefix = os.path.realpath(dep.prefix)
        assert names, f"no library of {dep.name} under {dep.prefix}"
        for name in names:
            lines = [line for line in out.splitlines() if re.search(rf"\blib{re.escape(name)}\.so", line)]
            assert lines or not required, f"bmb_dgemm does not load lib{name}: {out}"
            for line in lines:
                path = line.split("=>")[-1].split("(")[0].strip()
                assert os.path.realpath(path).startswith(prefix), (
                    f"bmb_dgemm loads {path}, not the lib{name} of {dep.prefix}"
                )

    def test_benchmarks(self):
        """run every benchmark at a tiny size, its result checked against a reference"""
        benchmarks = self._benchmarks()
        # Every one: 113 from 1.10.0, 104 in 1.9.0; an older release, the 26
        # this asked for before: a build missing most of them must fail.
        least = 26
        if self.spec.satisfies("@1.10:"):
            least = 113
        elif self.spec.satisfies("@1.9:"):
            least = 104
        assert len(benchmarks) >= least, f"only {len(benchmarks)} benchmarks installed"
        for path in benchmarks:
            name = os.path.basename(path)
            level = os.path.basename(os.path.dirname(path))
            size = ["-v", "64"] if level == "level1" else ["-m", "16"]
            with test_part(self, f"test_benchmarks_{name}", purpose=f"{name} is verified"):
                bench = which(path, required=True)
                out = bench("-x", "0", "-i", "1", *size, output=str.split, error=str.split,
                            ignore_errors=(77,))
                # An extension of the BLAS the library lacks (axpby, gemmt,
                # sbgemm, from 1.10): measures nothing, exits 77, says which
                # call.
                if bench.returncode == 77:
                    assert "has no cblas_" in out, f"{name} skipped without saying why: {out}"
                    continue
                assert "# verified: " in out, f"{name} did not check its result: {out}"

    def test_report(self):
        """turn a result file into a report"""
        ddot = which(
            join_path(self.prefix.libexec, "blas-microbenchmark", "level1", "bmb_ddot"),
            required=True,
        )
        ddot("-x", "0", "-i", "1", "-v", "8:32", "-o", "ddot.json", output=str.split)
        report = which(self.prefix.bin.bmb_report, required=True)
        out = report("ddot.json", output=str, error=str.split)
        assert out.startswith("<!doctype html>"), "bmb_report did not write an HTML page"
        assert '"routine": "ddot"' in out, "the page does not carry the result"

    def test_bmb_suite(self):
        """run two benchmarks with bmb_suite into a directory, and report it"""
        if self.spec.satisfies("@:1.8"):
            raise SkipTest("bmb_suite came with 1.9.0")
        run = which(self.prefix.bin.bmb_suite, required=True)
        run("--routine", "ddot,dgemm", "-o", "runs", "--",
            "-x", "0", "-i", "1", "-w", "0", "-v", "64", "-m", "16", error=str.split)
        for r in ["ddot", "dgemm"]:
            assert os.path.isfile(join_path("runs", r + ".json")), f"bmb_suite wrote no {r}.json"
        report = which(self.prefix.bin.bmb_report, required=True)
        out = report("runs", output=str, error=str.split)
        assert out.count('class="bmb-result"') == 2, "the page does not carry both results"

    def test_bmb_mcp(self):
        """start bmb_mcp, list its tools, and run a benchmark through it"""
        if self.spec.satisfies("@:1.9"):
            raise SkipTest("bmb_mcp came with 1.10.0")
        requests = "\n".join(json.dumps(r) for r in [
            {"jsonrpc": "2.0", "id": 1, "method": "tools/list"},
            {"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {
                "name": "run_benchmark",
                "arguments": {"routine": "ddot", "vector_size": "64",
                              "iterations": 1, "warmup_time": 0}}},
        ]) + "\n"
        done = subprocess.run(
            [self.prefix.bin.bmb_mcp, "--results-dir", "mcp"], input=requests,
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True, timeout=300,
        )
        replies = {r["id"]: r for r in map(json.loads, done.stdout.splitlines())}
        tools = [t["name"] for t in replies[1]["result"]["tools"]]
        assert "run_benchmark" in tools, f"bmb_mcp lists {tools}"
        run = replies[2]["result"]
        assert not run["isError"], f"run_benchmark failed: {run['content']}"
        assert run["structuredContent"]["verified"], "run_benchmark did not check its result"

    def test_man_pages(self):
        """check the manual pages, an alias per benchmark included"""
        man1 = self.prefix.share.man.man1
        pages = ["blas-microbenchmark.1", "bmb_report.1"]
        if not self.spec.satisfies("@:1.8"):
            pages.append("bmb_suite.1")
        if not self.spec.satisfies("@:1.9"):
            pages.append("bmb_mcp.1")
        for page in pages + [os.path.basename(b) + ".1" for b in self._benchmarks()]:
            assert os.path.isfile(join_path(man1, page)), f"no {page} in {man1}"
