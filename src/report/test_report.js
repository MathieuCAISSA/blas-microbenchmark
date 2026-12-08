/* Unit tests for the page's logic: the functions report.html exposes as
 * window.bmbReport, fed small hand-built results so that each decision of
 * #1 is pinned by a check that names it.
 *
 * test_bmb_report_js.sh inserts this file after the page's own script in a
 * real report and runs it in a headless browser. The outcome is written
 * into a pre element, id bmb-test-results, one "ok"/"FAIL" line per check,
 * which the shell script reads back from the DOM. (Not spelt as a tag here:
 * this source is in the DOM too, and the script would find it first.)
 *
 * Plain ES5, like the page, and never the two characters that would end
 * the <script> element this is pasted into: the harness refuses them. */

(function () {
  "use strict";

  var lines = [];
  var failures = 0;
  var R = window.bmbReport;

  function check(ok, what) {
    lines.push((ok ? "ok   " : "FAIL ") + what);
    if (!ok) { failures++; }
  }

  function eq(got, want, what) {
    var g = JSON.stringify(got), w = JSON.stringify(want);
    check(g === w, g === w ? what : what + ": got " + g + ", want " + w);
  }

  function near(got, want, what) {
    var ok = typeof got === "number" && Math.abs(got - want) <= 1e-9 * Math.max(1, Math.abs(want));
    check(ok, ok ? what : what + ": got " + got + ", want " + want);
  }

  function test(name, fn) {
    try {
      fn();
    } catch (e) {
      check(false, name + ": threw " + e);
    }
  }

  /* One benchmark's JSON, as the C side writes it. rows: [threads, dim1,
   * dim2 or null, time_s, gflops or null, gbytes_per_s or null, GEMM's K
   * under -K, dim3, or nothing (undefined), and --input's set or nothing]. */
  function result(o) {
    var r = {
      version: "1.0.0", backend: o.backend || "openblas",
      blas: o.blas === undefined ? "OpenBLAS 0.3.26 Haswell" : o.blas,
      machine: { cpu: o.cpu === undefined ? "Test CPU" : o.cpu, caches: o.caches || [] },
      routine: o.routine || "ddot",
      dim1_label: o.dim1Label || "Vector size",
      results: (o.rows || []).map(function (x) {
        var row = { thread_count: x[0], dim1: x[1], time_s: x[3] };
        if (x[2] !== null && x[2] !== undefined) { row.dim2 = x[2]; }
        if (x[4] !== null && x[4] !== undefined) { row.gflops = x[4]; }
        if (x[5] !== null && x[5] !== undefined) { row.gbytes_per_s = x[5]; }
        if (x[6] !== undefined) { row.dim3 = x[6]; }
        if (x[7] !== undefined) { row.set = x[7]; }
        return row;
      })
    };
    if (o.dim2Label) { r.dim2_label = o.dim2Label; }
    if (o.dim3Label) { r.dim3_label = o.dim3Label; }
    if (o.label) { r.label = o.label; }
    if (o.verified) { r.verified = true; }
    if (o.governor) { r.machine.governor = o.governor; }
    if (o.turbo !== undefined) { r.machine.turbo = o.turbo; }
    if (o.layout) { r.layout = o.layout; }
    if (o.run) { r.run = o.run; }
    if (o.kernels) { r.kernels = o.kernels; }
    if (o.path) { r.path = o.path; }
    if (o.peakGflops) { r.peak_gflops_per_core = o.peakGflops; }
    if (o.peakGbs) { r.peak_gbs = o.peakGbs; }
    if (o.types) { r.types = o.types; }
    return r;
  }

  function entry(file, o) { return { file: file, result: result(o) }; }

  var GEMM = { routine: "dgemm", dim1Label: "Matrix dim1 (M=K)", dim2Label: "Matrix dim2 (N)" };
  var GEMV = { routine: "dgemv", dim1Label: "Matrix dim1 (M)", dim2Label: "Matrix dim2 (N)" };

  function gemm(o) {
    var k;
    for (k in GEMM) { if (o[k] === undefined) { o[k] = GEMM[k]; } }
    return o;
  }

  function gemv(o) {
    var k;
    for (k in GEMV) { if (o[k] === undefined) { o[k] = GEMV[k]; } }
    return o;
  }

  function names(ids) { return ids.map(function (id) { return id.name; }); }
  function routine(model, name) { return model.routines.filter(function (rt) { return rt.name === name; })[0]; }
  function byName(model, name) { return model.identities.filter(function (id) { return id.name === name; })[0]; }

  if (!R) {
    check(false, "the page exposes window.bmbReport");
  } else {

    /* ---- Decision 1: what a series is, and merging ---- */

    test("merge", function () {
      var m = R.buildModel([
        entry("a.json", { rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("b.json", { rows: [[1, 16, null, 1e-6, 2, 16]] })
      ]);
      eq(m.identities.length, 1, "decision 1: two files with the same backend, BLAS, CPU and label are one series");
      eq(R.pointsOf(m.routines[0].seriesOrder[0]).map(function (p) { return p.d1; }).sort(function (a, b) { return a - b; }), [8, 16],
         "decision 1: the merged series has the points of both files");
      eq(m.identities[0].files, ["a.json", "b.json"], "decision 1: the series remembers both files");
    });

    test("arguments", function () {
      function run(trans) { return { cache: "hot", arguments: { trans: trans } }; }
      var m = R.buildModel([
        entry("nn.json", gemm({ run: run("NN"), rows: [[1, 64, 64, 1e-5, 10, null]] })),
        entry("old.json", gemm({ rows: [[1, 128, 128, 1e-5, 10, null]] })),
        entry("nt.json", gemm({ run: run("NT"), rows: [[1, 64, 64, 1e-5, 9, null]] }))
      ]);
      eq(m.identities.length, 2, "#221: --trans NT is a series of its own; NN and a file from before --trans are one");
      eq(names(m.identities), ["openblas", "openblas · trans NT"],
         "#221: the series that differs is named by its arguments, the defaults' by nothing");

      function args(a) { return { cache: "hot", arguments: a }; }
      m = R.buildModel([
        entry("old.json", { routine: "dtrsm", rows: [[1, 64, 64, 1e-5, 10, null]] }),
        entry("d.json", { routine: "dtrsm", run: args({ side: "L", uplo: "U", trans: "N", diag: "N" }),
                          rows: [[1, 128, 128, 1e-5, 10, null]] }),
        entry("v.json", gemv({ run: args({ trans: "N" }), rows: [[1, 64, 64, 1e-5, 1, 8]] })),
        entry("w.json", gemv({ rows: [[1, 128, 128, 1e-5, 1, 8]] }))
      ]);
      eq(names(m.identities), ["openblas"],
         "#291: side L, uplo U, trans N, diag N and gemv's single N are the defaults: one series with a file from before them");
      eq(names(R.buildModel([entry("u.json", { routine: "dtrsm", run: args({ side: "R", uplo: "L", diag: "U" }),
                                                rows: [[1, 64, 64, 1e-5, 10, null]] })]).identities),
         ["openblas · uplo L, side R, diag U"], "#291: and each other value names the series");
    });

    test("conditions always named", function () {
      var m = R.buildModel([
        entry("o.json", gemm({ run: { cache: "hot", arguments: { trans: "NN" } }, rows: [[1, 64, 64, 1e-5, 10, null]] })),
        entry("b.json", gemm({ backend: "blis", blas: "BLIS 2.0", run: { cache: "hot", arguments: { trans: "NT" } },
                               rows: [[1, 64, 64, 1e-5, 9, null]] }))
      ]);
      eq(names(m.identities), ["openblas", "blis · trans NT"],
         "#285: a series alone of its backend is still named by arguments other than the defaults");
      m = R.buildModel([
        entry("c.json", gemm({ layout: "col", run: { cache: "cold", ld_pad: 8, arguments: { side: "R", batch_count: 4 } },
                               rows: [[1, 64, 64, 1e-5, 10, null]] }))
      ]);
      eq(names(m.identities), ["openblas · column-major · cold cache · ld + 8 · side R, batch count 4"],
         "#285: a page of one file names the layout, cache, padding and arguments it was measured with");
    });

    test("batches", function () {
      function run(count, mode) { return { cache: "hot", arguments: { trans: "NN", batch_count: count, batch_mode: mode } }; }
      var m = R.buildModel([
        entry("one.json", gemm({ run: run(1, "loop"), rows: [[1, 64, 64, 1e-5, 10, null]] })),
        entry("loop.json", gemm({ run: run(64, "loop"), rows: [[1, 64, 64, 1e-3, 9, null]] })),
        entry("group.json", gemm({ run: run(64, "group"), rows: [[1, 64, 64, 1e-3, 11, null]] }))
      ]);
      eq(names(m.identities), ["openblas", "openblas · batch count 64", "openblas · batch count 64, batch mode group"],
         "#159: a batch is a series of its own, its count and mode in its name; one matrix in a loop is the plain call");
    });

    test("gemm's K", function () {
      var m = R.buildModel([
        entry("k.json", gemm({ dim1Label: "Matrix dim1 (M)",
                               rows: [[1, 64, 96, 1e-5, 10, null, 8], [1, 64, 96, 2e-5, 12, null, 32],
                                      [1, 128, 96, 3e-5, 14, null, 8]] })),
        entry("m.json", gemm({ rows: [[1, 64, 96, 1e-5, 11, null]] }))
      ]);
      eq(m.routines.map(function (rt) { return rt.title; }), ["dgemm", "dgemm, K = 8", "dgemm, K = 32"],
         "#215: a GEMM run with -K gets a section per K, after the one without, in the order of K");
      eq(m.routines.map(function (rt) { return rt.anchor; }), ["routine-dgemm", "routine-dgemm-k8", "routine-dgemm-k32"],
         "#215: each section has an anchor of its own");
      eq(R.pointsOf(m.routines[1].seriesOrder[0]).map(function (p) { return [p.d1, p.d2, p.d3]; })
           .sort(function (a, b) { return a[0] - b[0]; }), [[64, 96, 8], [128, 96, 8]],
         "#215: the K = 8 section holds the K = 8 points, with their K");
      eq(R.pointsOf(m.routines[0].seriesOrder[0])[0].d3, null, "#215: a point without -K has no K");
      eq(m.identities.length, 1, "#215: K is not part of the series: one library, one series");
    });

    test("a sweep of K alone", function () {
      function k(file, rows) {
        return entry(file, gemm({ dim1Label: "Matrix dim1 (M)", dim3Label: "Matrix dim3 (K)", rows: rows }));
      }
      var m = R.buildModel([
        k("k.json", [[1, 256, 256, 1e-5, 10, null, 8], [1, 256, 256, 2e-5, 12, null, 16],
                     [2, 256, 256, 1e-5, 20, null, 8], [2, 256, 256, 1e-5, 22, null, 16]]),
        k("more.json", [[1, 256, 256, 3e-5, 14, null, 32], [1, 256, 256, 5e-5, 15, null, 64]]),
        k("again.json", [[1, 256, 256, 2.5e-5, 11, null, 16]])
      ]);
      eq(m.routines.map(function (rt) { return rt.title; }), ["dgemm, K at 256 × 256"],
         "#284: K swept at one M x N is one section, not one per K with a single size each");
      var rt = m.routines[0];
      eq([rt.dim1Label, rt.dim2Label, rt.anchor], ["Matrix dim3 (K)", null, "routine-dgemm-ksweep"],
         "#284: charted against K, with an anchor of its own");
      eq(R.sizeData(rt, 1).xs, [8, 16, 32, 64], "#284: at 1 thread, a point a K");
      eq(R.sizeData(rt, 2).xs, [8, 16], "#284: at 2 threads, the Ks measured there");
      eq(R.pointSize(rt, 64, null), "K = 64", "#284: a point's size is its K");
      var p16 = R.pointsOf(rt.seriesOrder[0]).filter(function (p) { return p.threads === 1 && p.d1 === 16; })[0];
      eq(p16.runs.map(function (q) { return [q.d1, q.d2, q.d3]; }), [[256, 256, 16], [256, 256, 16]],
         "#284: a K measured twice is one point, whose runs keep their M, N and K for the raw data");
      eq(rt.duplicates.map(function (d) { return d.point.d3; }), [16], "#284: and the section says it was measured twice");

      m = R.buildModel([k("k.json", [[1, 64, 64, 1e-5, 10, null, 8], [1, 128, 128, 1e-5, 10, null, 8],
                                     [1, 64, 64, 1e-5, 10, null, 16]])]);
      eq(m.routines.map(function (rt) { return rt.title; }), ["dgemm, K = 8", "dgemm, K = 16"],
         "#284: with more than one M x N, still a section per K");
      m = R.buildModel([k("k.json", [[1, 256, 256, 1e-5, 10, null, 8]])]);
      eq(m.routines.map(function (rt) { return rt.title; }), ["dgemm, K = 8"], "#284: a single K, its own section");
    });

    test("merge, AOCL-BLAS builds", function () {
      function aocl(file, blas) { return entry(file, { backend: "aocl", blas: blas, rows: [[1, 8, null, 1e-6, 1, 8]] }); }
      eq(R.buildModel([aocl("a.json", "AOCL-BLAS 5.3.2 Build 20261015"),
                       aocl("b.json", "AOCL-BLAS 5.3.2 Build 20261102")]).identities.length, 1,
         "#66: two builds of one AOCL-BLAS release, on different days, are one series");
      eq(R.buildModel([aocl("a.json", "AOCL-BLAS 5.3.2 Build 20261015"),
                       aocl("b.json", "AOCL-BLAS 5.3 Build 20261015")]).identities.length, 2,
         "#66: two AOCL-BLAS releases are two series");
    });

    test("identity", function () {
      eq(R.buildModel([
        entry("a.json", { label: "a", rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("b.json", { label: "b", rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("c.json", { blas: "OpenBLAS 0.3.28 Zen", rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("d.json", { cpu: "Other CPU", rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("e.json", { backend: "blis", blas: "0.9.0", rows: [[1, 8, null, 1e-6, 1, 8]] })
      ]).identities.length, 5, "decision 1: a different label, BLAS version, CPU or backend is a different series");
    });

    test("routine order", function () {
      var names = ["zgemm", "dsymm", "sdot", "cgemm", "dgemv", "sgemm", "ddot", "dgemm", "daxpy", "sgemv", "saxpy",
                   "zherk", "ztrsm", "zdotc", "zhemm", "strsm", "dtrsm", "ssyrk", "dsyrk",
                   "dzasum", "izamax", "sasum", "scnrm2", "icamax", "scasum", "isamax", "dasum", "idamax", "dnrm2",
                   "dfoo", "afoo"];
      var m = R.buildModel(names.map(function (n) {
        return entry(n + ".json", { routine: n, rows: [[1, 8, null, 1e-6, 1, 8]] });
      }));
      eq(m.routines.map(function (rt) { return rt.name; }),
         ["afoo", "dfoo", "sasum", "dasum", "scasum", "dzasum", "saxpy", "daxpy", "sdot", "ddot", "zdotc",
          "isamax", "idamax", "icamax", "izamax", "dnrm2", "scnrm2", "sgemv", "dgemv",
          "sgemm", "dgemm", "cgemm", "zgemm", "zhemm", "zherk", "dsymm", "ssyrk", "dsyrk", "strsm", "dtrsm", "ztrsm"],
         "#6, #67, #269: routines by level, then by operation, its precisions in BLAS order s, d, c, z; " +
         "scasum with asum and i?amax s, d, c, z, from the table; a routine it does not know first, with no level, by its name");
    });

    test("duplicates", function () {
      var m = R.buildModel([
        entry("slow.json", { rows: [[1, 8, null, 2e-6, 1, 8]] }),
        entry("fast.json", { rows: [[1, 8, null, 1e-6, 2, 16]] }),
        entry("slower.json", { rows: [[1, 8, null, 3e-6, 0.5, 4]] })
      ]);
      var rt = m.routines[0];
      var pts = R.pointsOf(rt.seriesOrder[0]);
      eq(pts.length, 1, "decision 1: a point measured in three files is one point");
      eq(pts[0].file, "fast.json", "decision 1: the fastest measurement is kept, whatever the file order");
      eq(rt.duplicates.length, 2, "decision 1: each duplicate is recorded for the page to report");
      eq(rt.duplicates[0].other, "slow.json", "decision 1: a duplicate names the file that lost");
      near(rt.duplicates[0].gap, 100, "decision 1: the gap is how much slower the other file was, in %");
    });

    test("malformed", function () {
      var m = R.buildModel([
        { file: "empty.json", result: {} },
        null,
        entry("ok.json", { rows: [[1, 8, null, 1e-6, 1, 8]] })
      ]);
      eq(m.problems, ["empty.json could not be read: it is not a benchmark result",
                      "result 2 could not be read: it is not a benchmark result"],
         "a result that is not one is reported by name");
      eq(m.routines.length, 1, "a bad result does not take the good ones down with it");
    });

    test("names", function () {
      var m = R.buildModel([
        entry("a.json", { label: "a", rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("b.json", { label: "b", rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("c.json", { backend: "blis", blas: "0.9.0", rows: [[1, 8, null, 1e-6, 1, 8]] })
      ]);
      eq(names(m.identities), ["openblas · a", "openblas · b", "blis"],
         "legend names: the backend alone when it is unique, plus only what tells same-backend series apart");

      m = R.buildModel([
        entry("a.json", { blas: "OpenBLAS 0.3.26 Haswell MAX_THREADS=64", rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("b.json", { blas: "OpenBLAS 0.3.28 Haswell MAX_THREADS=64", rows: [[1, 8, null, 1e-6, 1, 8]] })
      ]);
      eq(names(m.identities), ["openblas · OpenBLAS 0.3.26", "openblas · OpenBLAS 0.3.28"],
         "legend names: the BLAS version shortened to its first two words");

      m = R.buildModel([
        entry("a.json", { cpu: "implementer 0x41, part 0xd49", rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("b.json", { cpu: "Intel Thing", rows: [[1, 8, null, 1e-6, 1, 8]] })
      ]);
      eq(names(m.identities), ["openblas · Arm Neoverse-N2", "openblas · Intel Thing"],
         "legend names: the CPU, aarch64 codes named for display");
    });

    /* ---- Decision 2: colours and the reference ---- */

    test("slots", function () {
      var m = R.buildModel([
        entry("1.json", { backend: "blis", blas: "", rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("2.json", { backend: "armpl", blas: "", rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("3.json", { backend: "openblas", rows: [[1, 8, null, 1e-6, 1, 8]] })
      ]);
      eq(names(m.identities), ["openblas", "armpl", "blis"],
         "decision 2: OpenBLAS first, then by name, never by file order");
      eq(m.identities.map(function (id) { return id.slot; }), [1, 2, 3], "colour slots follow that order");

      var many = [];
      for (var i = 1; i <= 9; i++) { many.push(entry(i + ".json", { label: "l" + i, rows: [[1, 8, null, 1e-6, 1, 8]] })); }
      m = R.buildModel(many);
      eq(m.identities.map(function (id) { return id.slot; }), [1, 2, 3, 4, 5, 6, 7, 8, 0],
         "a ninth series gets no colour rather than a made-up one");
    });

    test("reference", function () {
      var m = R.buildModel([
        entry("1.json", gemm({ backend: "blis", blas: "", rows: [[1, 8, 8, 1e-6, 1, 8]] })),
        entry("2.json", gemm({ backend: "openblas", rows: [[1, 8, 8, 1e-6, 1, 8]] })),
        entry("3.json", { backend: "netlib", blas: "", rows: [[1, 8, null, 1e-6, 1, 8]] })
      ]);
      var cand = R.comparable(m.identities, m.routines);
      eq(names(cand), ["openblas", "blis"],
         "decision 2: only series measured next to another can be the reference; OpenBLAS is the default");
      var blis = byName(m, "blis");
      eq(R.referenceFor(routine(m, "dgemm"), blis).name, "blis", "decision 2: the chosen reference is used where it was measured");
      eq(R.referenceFor(routine(m, "ddot"), blis).name, "netlib", "decision 2: elsewhere the routine's own first series is");
      eq(R.referenceFor(routine(m, "dgemm"), null).name, "openblas", "decision 2: no choice means OpenBLAS");
    });

    test("ratios", function () {
      var m = R.buildModel([
        entry("o.json", gemm({ rows: [[1, 64, 64, 1, 10, null], [1, 128, 128, 1, 20, null]] })),
        entry("b.json", gemm({ backend: "blis", blas: "", rows: [[1, 64, 64, 1, 20, null], [1, 128, 128, 1, 10, null]] })),
        entry("n.json", gemm({ backend: "netlib", blas: "", rows: [[1, 256, 256, 1, 1, null]] }))
      ]);
      var rt = routine(m, "dgemm");
      var sd = R.sizeData(rt, 1);
      var rd = R.ratioData(rt, sd.list, sd.slice, 1, byName(m, "openblas"));
      eq(rd.series.map(function (x) { return x.identity.name; }), ["blis", "netlib"], "decision 2: one ratio curve per other series");
      eq(rd.series[0].points, [{ x: 64, y: 2 }, { x: 128, y: 0.5 }], "decision 2: each ratio is series over reference, point by point");
      eq(rd.worst, 2, "the worst ratio counts 2x slower like 2x faster");
      eq(rd.notes, ["netlib has no point in common with openblas at 1 thread, so it is not in the comparison chart."],
         "a series with nothing in common with the reference is a note, not an empty curve");
      eq(R.ratioData(rt, sd.list, sd.slice, 1, byName(m, "nonexistent")), null, "no ratio chart without the reference");
    });

    test("ratio axis", function () {
      eq(R.ratioDomain(1), [0.8, 1.25], "decision 2: the ratio axis spans at least x0.8 to x1.25");
      near(R.ratioDomain(2)[0] * R.ratioDomain(2)[1], 1, "decision 2: the log axis is centred on x1");
      eq(R.ratioTicks([0.8, 1.25]), [0.8, 1, 1.25], "a short ratio axis keeps x0.8 and x1.25");
      eq(R.ratioTicks(R.ratioDomain(20)), [0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10, 20], "a long one drops them");
    });

    test("thinTicks", function () {
      function decade(px) { return function (v) { return -px * Math.log(v) / Math.LN10; }; }
      eq(R.thinTicks([0.8, 1, 1.25], decade(100), 16), [1], "log ticks closer than 16px are dropped, x1 kept");
      eq(R.thinTicks([0.8, 1, 1.25], decade(1000), 16), [0.8, 1, 1.25], "log ticks far enough apart all stay");
      eq(R.thinTicks([0.5, 0.8, 1, 1.25, 2], decade(100), 16), [0.5, 1, 2], "the ones nearest x1 crowd out first");
    });

    /* ---- Decision 3: threads and slicing ---- */

    test("default threads", function () {
      var m = R.buildModel([
        entry("o.json", gemm({ rows: [[1, 8, 8, 1, 1, null], [2, 8, 8, 1, 1, null], [4, 8, 8, 1, 1, null]] })),
        entry("b.json", gemm({ backend: "blis", blas: "", rows: [[1, 8, 8, 1, 1, null], [2, 8, 8, 1, 1, null]] }))
      ]);
      eq(R.defaultThreads(routine(m, "dgemm")), { all: [1, 2, 4], shared: [1, 2], initial: 2 },
         "decision 3: the default is the highest thread count every series has");
      m = R.buildModel([
        entry("o.json", gemm({ rows: [[4, 8, 8, 1, 1, null]] })),
        entry("b.json", gemm({ backend: "blis", blas: "", rows: [[1, 8, 8, 1, 1, null]] }))
      ]);
      eq(R.defaultThreads(routine(m, "dgemm")).initial, 4, "decision 3: none shared, the highest overall");
    });

    test("slices", function () {
      var m = R.buildModel([
        entry("d.json", { rows: [[1, 8, null, 1, 1, 1], [1, 16, null, 1, 1, 1]] }),
        entry("sq.json", gemv({ rows: [[1, 8, 8, 1, 1, 1], [1, 16, 16, 1, 1, 1]] }))
      ]);
      var s = R.sliceForSize(routine(m, "ddot"), 1);
      eq([s.label, s.note, s.pick({ d1: 8, d2: null })], ["Vector size", undefined, 8], "level 1: plotted against its one size");

      s = R.sliceForSize(routine(m, "dgemv"), 1);
      eq([s.label, s.note], ["Size (M=N)", "square matrices"], "decision 3: without -M, plotted against the square size");

      m = R.buildModel([entry("g.json", gemv({ rows: [[1, 8, 8, 1, 1, 1], [1, 8, 16, 1, 1, 1], [1, 16, 8, 1, 1, 1], [1, 16, 16, 1, 1, 1]] }))]);
      s = R.sliceForSize(m.routines[0], 1);
      eq([s.keep({ d1: 16, d2: 16 }), s.keep({ d1: 8, d2: 16 })], [true, false], "decision 3: a grid is sliced to its squares");
      check(/heatmap/.test(s.note), "decision 3: and the slice says where the other shapes went");

      m = R.buildModel([entry("f.json", gemv({ rows: [[1, 8, 100, 1, 1, 1], [1, 16, 100, 1, 1, 1]] }))]);
      s = R.sliceForSize(m.routines[0], 1);
      eq([s.label, s.note, s.pick({ d1: 16, d2: 100 })], ["Matrix dim1 (M)", "Matrix dim2 (N) = 100", 16],
         "a fixed second size is plotted against the first, and named");
      m = R.buildModel([entry("f.json", gemv({ rows: [[1, 100, 8, 1, 1, 1], [1, 100, 16, 1, 1, 1]] }))]);
      s = R.sliceForSize(m.routines[0], 1);
      eq([s.label, s.pick({ d1: 100, d2: 16 })], ["Matrix dim2 (N)", 16], "a fixed first size is plotted against the second");
    });

    test("band", function () {
      function band(rows) {
        return R.buildModel([entry("b.json", { routine: "dgbmv", dim1Label: "Matrix dim1 (N)", dim2Label: "Matrix dim2 (K)",
                                                rows: rows })]).routines[0];
      }
      var rt = band([[1, 64, 64, 1, 1, 1], [1, 256, 256, 1, 1, 1]]);
      var s = R.sliceForSize(rt, 1);
      eq([s.label, s.note], ["Matrix dim1 (N)", "K = N"], "#286: a band without -M, against N, K being N: not square matrices");
      eq(R.sizeData(rt, 1).xs, [64, 256], "#286: and every N on it");

      rt = band([[1, 64, 4, 1, 1, 1], [1, 64, 16, 1, 1, 1], [1, 256, 4, 1, 1, 1], [1, 256, 16, 1, 1, 1], [1, 1024, 4, 1, 1, 1],
                 [2, 64, 4, 1, 2, 2], [2, 64, 16, 1, 2, 2], [2, 256, 4, 1, 2, 2], [2, 256, 16, 1, 2, 2]]);
      s = R.sliceForSize(rt, 1);
      eq([s.label, s.note], ["Matrix dim1 (N)", "Matrix dim2 (K) = 4; the other K are in the heatmap"],
         "#286: N and K swept, against N at the K measured at the most N");
      eq(R.sizeData(rt, 1).xs, [64, 256, 1024], "#286: where the square diagonal had one point");
      eq(R.sliceForSize(rt, 2).note, "Matrix dim2 (K) = 16; the other K are in the heatmap",
         "#286: at as many N each, the largest K");
      eq(R.threadData(rt).chosen, { d1: 256, d2: 16 }, "#286: thread scaling at the largest N and K measured at every thread count");
      var hd = R.heatData(rt, 1);
      eq([hd.d1s, hd.d2s], [[64, 256, 1024], [4, 16]], "#286: the heatmap, N against K");

      rt = band([[1, 64, 4, 1, 1, 1], [1, 64, 16, 1, 1, 1]]);
      eq(R.sliceForSize(rt, 1).label, "Matrix dim2 (K)", "#286: one N, against K");
    });

    test("sizeData", function () {
      var m = R.buildModel([entry("g.json", gemv({ rows: [[1, 8, 8, 1, 1, 1], [1, 8, 16, 1, 1, 1], [2, 16, 16, 1, 1, 1], [1, 16, 16, 1, 1, 1]] }))]);
      var rt = m.routines[0];
      var sd = R.sizeData(rt, 1);
      eq(sd.xs, [8, 16], "the size chart has the slice's points at the chosen thread count");
      eq(sd.list[0].points.length, 2, "and only those");
      eq(Object.keys(rt.seriesOrder[0]).sort(), ["identity", "points"], "computing a chart leaves the series alone");
    });

    test("threadData", function () {
      var m = R.buildModel([
        entry("o.json", gemm({ rows: [[1, 64, 64, 1, 10, null], [2, 64, 64, 1, 15, null], [1, 128, 128, 1, 10, null], [2, 128, 128, 1, 20, null]] })),
        entry("b.json", gemm({ backend: "blis", blas: "", rows: [[1, 64, 64, 1, 10, null], [2, 64, 64, 1, 20, null], [1, 128, 128, 1, 10, null]] }))
      ]);
      var td = R.threadData(routine(m, "dgemm"));
      eq(td.chosen, { d1: 64, d2: 64 }, "thread scaling: at the largest size every series measured at all its thread counts");
      near(td.series[0].points[1].efficiency, 0.75, "thread scaling: efficiency against ideal linear scaling");
      eq(td.series[0].ideal, [{ x: 1, y: 10 }, { x: 2, y: 20 }], "thread scaling: ideal is linear from the lowest count");

      m = R.buildModel([
        entry("o.json", gemm({ rows: [[1, 64, 64, 1, 10, null], [2, 64, 64, 1, 15, null], [1, 128, 128, 1, 10, null], [2, 128, 128, 1, 20, null]] })),
        entry("b.json", gemm({ backend: "blis", blas: "", rows: [[1, 256, 256, 1, 10, null], [2, 256, 256, 1, 20, null]] }))
      ]);
      td = R.threadData(routine(m, "dgemm"));
      eq([td.chosen, td.series[0].size, td.series[1].size], [null, { d1: 128, d2: 128 }, { d1: 256, d2: 256 }],
         "thread scaling: no common size, each series at its own largest");

      m = R.buildModel([
        entry("o.json", gemm({ rows: [[1, 64, 64, 1, 10, null], [2, 64, 64, 1, 15, null]] })),
        entry("b.json", gemm({ backend: "blis", blas: "", rows: [[1, 64, 64, 1, 10, null], [2, 128, 128, 1, 20, null]] }))
      ]);
      eq(R.threadData(routine(m, "dgemm")).notes,
         ["blis has no size measured at every one of its thread counts, so it is not in the thread-scaling chart."],
         "thread scaling: a series with no complete size is a note");

      m = R.buildModel([entry("o.json", gemm({ rows: [[1, 64, 64, 1, 10, null]] }))]);
      eq(R.threadData(routine(m, "dgemm")), null, "no thread-scaling chart from one thread count");
    });

    /* ---- The heatmap ---- */

    test("heatmap", function () {
      var grid = [[1, 8, 8, 1, 1, null], [1, 8, 16, 1, 2, null], [1, 16, 8, 1, 3, null], [1, 16, 16, 1, 4, null]];
      var m = R.buildModel([entry("g.json", gemv({ rows: grid.concat([[2, 8, 8, 1, 1, null], [2, 16, 16, 1, 1, null]]) }))]);
      var rt = m.routines[0];
      var hd = R.heatData(rt, 1);
      eq([hd.d1s, hd.d2s, hd.vmax], [[8, 16], [8, 16], 4], "heatmap: both axes and one colour scale for every map");
      eq(R.heatData(rt, 2), null, "heatmap: the -M diagonal alone is not a grid");
      eq(R.threadsWithGrid(rt), [1], "heatmap: the page can say which thread count has the grid");
      eq([R.heatStep(0, 4), R.heatStep(2, 4), R.heatStep(4, 4)], [1, 4, R.STEPS], "heatmap: steps from 1 to the top of the ramp");

      m = R.buildModel([entry("d.json", { rows: [[1, 8, null, 1, 1, 1], [1, 16, null, 1, 1, 1]] })]);
      eq(R.heatData(m.routines[0], 1), null, "heatmap: none for a routine with one size");
    });

    /* ---- Cache markers ---- */

    test("cacheMarkers", function () {
      var caches = [{ level: 1, type: "data", size_bytes: 32768 },
                    { level: 1, type: "instruction", size_bytes: 32768 },
                    { level: 2, type: "unified", size_bytes: 1048576 }];
      /* Working set = GB/s x 1e9 x time: 16K, 64K, 256K bytes. */
      var rows = [[1, 1024, null, 1e-6, 1, 16.384], [1, 4096, null, 1e-6, 1, 65.536], [1, 16384, null, 1e-6, 1, 262.144]];
      var m = R.buildModel([entry("d.json", { caches: caches, rows: rows })]);
      var sd = R.sizeData(m.routines[0], 1);
      var mk = R.cacheMarkers(sd.list, sd.slice);
      eq(mk.length, 1, "cache markers: only where the sweep crosses a data cache; L1i and a cache past the end are not drawn");
      eq(mk[0].label, "L1d 32K", "cache markers: named by level, type and size");
      near(mk[0].x, 2048, "cache markers: placed by log interpolation of the working set");

      m = R.buildModel([
        entry("a.json", { caches: caches, rows: rows }),
        entry("b.json", { cpu: "Other", caches: [{ level: 1, type: "data", size_bytes: 49152 }], rows: rows })
      ]);
      sd = R.sizeData(m.routines[0], 1);
      eq(R.cacheMarkers(sd.list, sd.slice), [], "cache markers: none when the series ran on different caches");
    });

    /* ---- --verify ---- */

    test("verification", function () {
      var m = R.buildModel([
        entry("a.json", { verified: true, rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("b.json", { rows: [[1, 16, null, 1e-6, 1, 8]] }),
        entry("c.json", { backend: "blis", blas: "", verified: true, rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("d.json", { backend: "netlib", blas: "", rows: [[1, 8, null, 1e-6, 1, 8]] })
      ]);
      eq(m.identities.map(function (id) { return R.verificationText(id); }), ["1 of 2 files", "yes", "no"],
         "a series is verified when all its files are, partly when some are, not when none is");
      eq(R.anyVerified(m.identities), true, "the Verified columns appear once some result is verified");
      var pts = R.pointsOf(m.routines[0].seriesOrder[0]);
      eq(pts.map(function (p) { return p.d1 + ":" + p.verified; }).sort(), ["16:false", "8:true"],
         "each point knows whether the file it came from was verified");

      m = R.buildModel([entry("a.json", { rows: [[1, 8, null, 1e-6, 1, 8]] })]);
      eq(R.anyVerified(m.identities), false, "and not before: a report of older results gets no column of \"no\"");
    });

    /* ---- Repeated runs and noise (#4) ---- */

    test("statistics", function () {
      eq(R.median([3, 1, 2]), 2, "median: odd count");
      eq(R.median([4, 1, 3, 2]), 2.5, "median: even count, the mean of the middle two");
      /* p-values checked against an independent count, in Python, of
       * every way of splitting the pooled ranks. */
      var t = R.mannWhitney([1, 2, 3, 4], [5, 6, 7, 8]);
      eq(t.u, 0, "Mann-Whitney: U is 0 when all of a is below all of b");
      near(t.p, 2 / 70, "Mann-Whitney: exact two-sided p, 4 against 4 fully apart");
      t = R.mannWhitney([1, 3, 5, 7], [2, 4, 6, 8]);
      eq(t.u, 6, "Mann-Whitney: U when interleaved");
      near(t.p, 0.6857142857, "Mann-Whitney: interleaved is far from significant");
      near(R.mannWhitney([5, 6, 7, 8, 9], [1, 2, 3]).p, 0.0357142857, "Mann-Whitney: unequal sizes");
      near(R.mannWhitney([1, 1, 2, 3, 3], [3, 4, 4, 5, 6]).p, 0.0238095238, "Mann-Whitney: ties at mid-ranks, exact");
      var a12 = [], b12 = [], i;
      for (i = 1; i <= 12; i++) { a12.push(i); b12.push(i + 12); }
      t = R.mannWhitney(a12, b12);
      eq(t.exact, false, "Mann-Whitney: past 20000 splits, the normal approximation");
      eq(Math.abs(t.p - 3.658455e-5) < 1e-6, true, "Mann-Whitney: normal approximation with continuity correction");

      near(R.minP(3, 3), 0.1, "3 runs against 3 can never reach p < 0.05");
      near(R.minP(4, 4), 2 / 70, "4 against 4 can");
      eq(R.minP(3, 5) < R.ALPHA, true, "and so can 3 against 5");

      eq(R.noiseVerdict([1, 2, 3, 4], [5, 6, 7, 8]).verdict, "faster", "verdict: lower times beyond noise are faster");
      eq(R.noiseVerdict([5, 6, 7, 8], [1, 2, 3, 4]).verdict, "slower", "verdict: and higher ones slower");
      eq(R.noiseVerdict([1, 3, 5, 7], [2, 4, 6, 8]).verdict, "noise", "verdict: interleaved runs are noise");
      eq(R.noiseVerdict([1, 2, 3], [4, 5, 6]).verdict, "few", "verdict: too few runs is not called noise");
      eq(R.noiseVerdict([1], [2]).verdict, "few", "verdict: one run each, nothing to test");
    });

    test("repeated runs", function () {
      function runs(file, backend, time, rate) {
        return entry(file, gemm({ backend: backend, blas: backend === "openblas" ? undefined : "",
                                  rows: [[1, 64, 64, time, rate, null]] }));
      }
      var m = R.buildModel([
        runs("o1.json", "openblas", 1.0, 10), runs("o2.json", "openblas", 1.1, 9), runs("o3.json", "openblas", 1.2, 8),
        runs("o4.json", "openblas", 1.3, 7),
        runs("b1.json", "blis", 2.0, 5), runs("b2.json", "blis", 2.1, 4.8), runs("b3.json", "blis", 2.2, 4.5),
        runs("b4.json", "blis", 2.3, 4.3),
        runs("n1.json", "netlib", 1.05, 9.5), runs("n2.json", "netlib", 1.15, 8.5), runs("n3.json", "netlib", 1.25, 7.5),
        runs("n4.json", "netlib", 1.35, 6.5)
      ]);
      var rt = routine(m, "dgemm");
      var o = R.pointsOf(rt.seriesOrder[0])[0];
      eq(o.runs.length, 4, "every run of a point is kept");
      eq(o.file, "o1.json", "the point drawn is still the fastest run");
      eq(R.runSpread(o, "gflops"), { n: 4, median: 8.5, slowest: 7 }, "the spread: how many runs, their median, the slowest");

      var sd = R.sizeData(rt, 1);
      var rd = R.ratioData(rt, sd.list, sd.slice, 1, byName(m, "openblas"));
      var blis = rd.series.filter(function (x) { return x.identity.name === "blis"; })[0].points[0];
      var netlib = rd.series.filter(function (x) { return x.identity.name === "netlib"; })[0].points[0];
      eq([blis.verdict, blis.hollow], ["slower", false], "a series slower in every run is beyond noise, a full dot");
      eq(/^slower beyond noise \(median of the runs\), p = 0\.029 \(4 and 4 runs\)$/.test(blis.extra), true,
         "its tooltip says which way, from the medians, with p and the runs: " + blis.extra);
      eq(/^within noise, p = /.test(netlib.extra), true, "a hollow point's tooltip says within noise: " + netlib.extra);
      eq([netlib.verdict, netlib.hollow], ["noise", true], "runs that interleave with the reference's are noise, a hollow dot");
      eq(rd.notes.some(function (n) { return /Mann-Whitney U/.test(n); }), true, "the chart says how the dots were tested");

      m = R.buildModel([runs("o1.json", "openblas", 1, 10), runs("o2.json", "openblas", 1.1, 9),
                        runs("b1.json", "blis", 2, 5), runs("b2.json", "blis", 2.1, 4.8)]);
      rt = routine(m, "dgemm");
      sd = R.sizeData(rt, 1);
      rd = R.ratioData(rt, sd.list, sd.slice, 1, byName(m, "openblas"));
      eq([rd.series[0].points[0].verdict, rd.series[0].points[0].hollow], ["few", false],
         "2 runs against 2: not called noise, and not hollow");
      eq(rd.notes.some(function (n) { return /too few runs/.test(n); }), true, "and the chart says it takes more runs");
    });

    /* ---- History of a library (#9) ---- */

    test("bmb_suite's names", function () {
      function lib(file, version, label, cpu) {
        return entry(file, gemm({ blas: "OpenBLAS " + version + " Haswell", label: label, cpu: cpu,
                                  rows: [[1, 64, 64, 1, 10, null], [1, 128, 128, 1, 10, null]] }));
      }
      var m = R.buildModel([lib("a.json", "0.3.26", "openblas-0.3.26"), lib("b.json", "0.3.28", "openblas-0.3.28"),
                            lib("c.json", "0.3.29", "openblas-0.3.29"), lib("t.json", "0.3.26", "turbo")]);
      eq(names(m.identities), ["openblas · openblas-0.3.26", "openblas · openblas-0.3.28", "openblas · openblas-0.3.29",
                               "openblas · turbo"],
         "#287: a series is named by its label, not by its version as well once the label tells it apart");
      var groups = R.historyGroups(m.identities);
      eq(groups.map(function (g) { return g.map(function (id) { return id.label; }); }),
         [["openblas-0.3.26", "openblas-0.3.28", "openblas-0.3.29"]],
         "#287: labels that name the versions make one history, another label at one of them none of it");
      eq(R.historyData(routine(m, "dgemm"), groups[0], 1).name, "openblas", "#287: named after the library, not one of its labels");

      m = R.buildModel([lib("a.json", "0.3.26", "turbo"), lib("b.json", "0.3.28", "turbo"), lib("c.json", "0.3.29", "turbo"),
                        lib("d.json", "0.3.26", "base"), lib("e.json", "0.3.28", "base"), lib("f.json", "0.3.29", "base")]);
      eq(R.historyGroups(m.identities).map(function (g) { return g[0].label + " " + g.length; }), ["base 3", "turbo 3"],
         "#287: two labels on the same versions, two conditions: a history each");
      eq(names(m.identities).slice(0, 2), ["openblas · base · OpenBLAS 0.3.26", "openblas · base · OpenBLAS 0.3.28"],
         "#287: the version where the label does not tell the series apart");

      m = R.buildModel([lib("a.json", "0.3.26", "a", "CPU one"), lib("b.json", "0.3.26", "b", "CPU two")]);
      eq(names(m.identities), ["openblas · a", "openblas · b"], "#287: the CPU, told apart by the labels already, left out");
    });

    test("history", function () {
      eq(R.versionOf("OpenBLAS 0.3.26 NO_LAPACKE DYNAMIC_ARCH Haswell MAX_THREADS=64"), "0.3.26", "version: the first dotted number");
      eq(R.versionOf("FlexiBLAS 3.5.0, OPENBLAS-OPENMP"), "3.5.0", "version: FlexiBLAS's own");
      eq(R.versionOf(""), "", "version: none");
      eq(R.compareVersions("0.3.9", "0.3.26") < 0, true, "versions compare number by number: 0.3.9 before 0.3.26");
      eq(R.compareVersions("1.0", "1.0.0"), 0, "a missing number counts as 0");
      eq(R.compareVersions("", "1.0") > 0, true, "a version comes before none");

      function v(file, version, rows, extra) {
        var o = gemm({ blas: "OpenBLAS " + version + " Haswell", rows: rows });
        var k;
        for (k in (extra || {})) { o[k] = extra[k]; }
        return entry(file, o);
      }
      var base = [[1, 64, 64, 1, 10, null], [1, 128, 128, 1, 10, null]];
      var m = R.buildModel([
        v("a.json", "0.3.26", base.concat([[1, 256, 256, 1, 10, null]])),
        v("b.json", "0.3.9", base),
        v("c.json", "0.3.28", base),
        v("l1.json", "0.3.26", base, { label: "turbo" }),
        v("l2.json", "0.3.28", base, { label: "turbo" })
      ]);
      var groups = R.historyGroups(m.identities);
      eq(groups.length, 1, "a history needs three versions: the two labelled ones are the comparison chart's");
      eq(groups[0].map(function (id) { return R.versionOf(id.blas); }), ["0.3.9", "0.3.26", "0.3.28"], "oldest to newest");
      var hd = R.historyData(routine(m, "dgemm"), groups[0], 1);
      eq([hd.d1, hd.d2], [128, 128], "at the largest point every version measured, not 256");
      eq(hd.points.map(function (p) { return p.label + ":" + p.y; }), ["0.3.9:10", "0.3.26:10", "0.3.28:10"], "one value per version");
      eq(hd.points.some(function (p) { return p.flag; }), false, "single runs: nothing called a regression");
      eq(/several times/.test(hd.notes.join(" ")), true, "and the page says to measure each version several times");

      /* Four runs of each of the last two versions, the newest slower in
       * every run: a regression beyond noise. */
      var runs = [];
      [1.0, 1.01, 1.02, 1.03].forEach(function (t, i) {
        runs.push(v("o" + i + ".json", "0.3.26", [[1, 128, 128, t, 10 / t, null]]));
        runs.push(v("n" + i + ".json", "0.3.28", [[1, 128, 128, t * 1.5, 10 / (t * 1.5), null]]));
      });
      m = R.buildModel([v("old.json", "0.3.9", [[1, 128, 128, 1, 10, null]])].concat(runs));
      hd = R.historyData(routine(m, "dgemm"), R.historyGroups(m.identities)[0], 1);
      eq(hd.points.map(function (p) { return p.flag || ""; }), ["", "", "slower"], "the newest, slower in every run, is flagged");
      eq(hd.points[2].verdict, "slower", "beyond noise, by Mann-Whitney");
      eq(hd.points[1].verdict, "few", "one run against four is not enough to tell");
      eq(R.historyData(routine(m, "dgemm"), R.historyGroups(m.identities)[0], 2).notes.length > 0, true,
         "at a thread count the versions did not measure: a note, no chart");

      m = R.buildModel([
        v("a.json", "0.3.9", base), v("b.json", "0.3.26", base), v("c.json", "0.3.28", base),
        v("d.json", "0.3.9", base, { label: "turbo" }), v("e.json", "0.3.26", base, { label: "turbo" }),
        v("f.json", "0.3.28", base, { label: "turbo" })
      ]);
      eq(R.historyGroups(m.identities).map(function (g) { return R.historyData(routine(m, "dgemm"), g, 1).name; }).sort(),
         ["openblas", "openblas · turbo"], "two histories of one library are told apart by their label");

      var cold = { run: { cache: "cold" } };
      m = R.buildModel([
        v("a.json", "0.3.9", base), v("b.json", "0.3.26", base), v("c.json", "0.3.28", base),
        v("d.json", "0.3.9", base, cold), v("e.json", "0.3.26", base, cold), v("f.json", "0.3.28", base, cold)
      ]);
      eq(R.historyGroups(m.identities).length, 2, "and by their cache (#160): hot and cold are two histories");

      var random = { run: { fill: "random" } };
      m = R.buildModel([
        v("a.json", "0.3.9", base), v("b.json", "0.3.26", base), v("c.json", "0.3.28", base),
        v("d.json", "0.3.9", base, random), v("e.json", "0.3.26", base, random), v("f.json", "0.3.28", base, random)
      ]);
      eq(R.historyGroups(m.identities).length, 2, "and by their fill (#335): the pattern's and random's");

      var files = { run: { inputs: [{ A: { file: "a.mtx", sha256: "aa" } }] } };
      m = R.buildModel([
        v("a.json", "0.3.9", base), v("b.json", "0.3.26", base), v("c.json", "0.3.28", base),
        v("d.json", "0.3.9", base, files), v("e.json", "0.3.26", base, files), v("f.json", "0.3.28", base, files)
      ]);
      eq(R.historyGroups(m.identities).length, 2, "and by their input files (#336): the fill's and the files'");

      var padded = { run: { ld_pad: 8 } };
      m = R.buildModel([
        v("a.json", "0.3.9", base), v("b.json", "0.3.26", base), v("c.json", "0.3.28", base),
        v("d.json", "0.3.9", base, padded), v("e.json", "0.3.26", base, padded), v("f.json", "0.3.28", base, padded)
      ]);
      eq(R.historyGroups(m.identities).length, 2, "and by their padding (#163)");

      var transposed = { run: { arguments: { trans: "TN" } } };
      m = R.buildModel([
        v("a.json", "0.3.9", base), v("b.json", "0.3.26", base), v("c.json", "0.3.28", base),
        v("d.json", "0.3.9", base, transposed), v("e.json", "0.3.26", base, transposed),
        v("f.json", "0.3.28", base, transposed)
      ]);
      eq(R.historyGroups(m.identities).length, 2, "and by their arguments (#221, #269): TN and NN are two histories");

      var star = { run: { star: { cpus: "0-3" } } };
      m = R.buildModel([
        v("a.json", "0.3.9", base), v("b.json", "0.3.26", base), v("c.json", "0.3.28", base),
        v("d.json", "0.3.9", base, star), v("e.json", "0.3.26", base, star), v("f.json", "0.3.28", base, star)
      ]);
      eq(R.historyGroups(m.identities).length, 2, "and by --star (#173): instances and threads are two histories");
    });

    /* ---- FlexiBLAS (#5) ---- */

    test("flexiblas", function () {
      var m = R.buildModel([
        entry("o.json", gemm({ backend: "flexiblas/openblas-openmp", blas: "FlexiBLAS 3.5.0, OPENBLAS-OPENMP",
                               rows: [[1, 64, 64, 1, 10, null]] })),
        entry("b.json", gemm({ backend: "flexiblas/blis-openmp", blas: "FlexiBLAS 3.5.0, BLIS-OPENMP",
                               rows: [[1, 64, 64, 1, 8, null]] }))
      ]);
      eq(m.identities.map(function (id) { return id.name; }).sort(), ["flexiblas/blis-openmp", "flexiblas/openblas-openmp"],
         "one FlexiBLAS build, two libraries loaded: two series, each named after its library");
      eq(routine(m, "dgemm").seriesOrder.length, 2, "and two curves on the same chart");
    });

    /* ---- --layout (#7) ---- */

    test("layout", function () {
      var m = R.buildModel([
        entry("old.json", gemm({ rows: [[1, 64, 64, 1, 10, null]] })),
        entry("row.json", gemm({ layout: "row", rows: [[1, 128, 128, 1, 10, null]] })),
        entry("col.json", gemm({ layout: "col", rows: [[1, 64, 64, 1, 12, null]] })),
        entry("ddot.json", { rows: [[1, 1024, null, 1e-6, 2, 16]] })
      ]);
      eq(m.identities.map(function (id) { return id.name; }), ["openblas", "openblas · column-major"],
         "a column-major run is its own series, named so; row-major keeps the plain name");
      var row = byName(m, "openblas");
      eq(row.files, ["old.json", "row.json", "ddot.json"],
         "files without a layout (before 1.4, and vector routines) merge with row-major ones");
      eq(routine(m, "dgemm").seriesOrder.length, 2, "dgemm has the two layouts as two curves");
      eq(routine(m, "ddot").seriesOrder.map(function (s) { return s.identity.name; }), ["openblas"],
         "a vector routine stays in the library's one series");
    });

    /* ---- The kernels a library chose (#162) ---- */

    test("kernels", function () {
      var m = R.buildModel([
        entry("a.json", { kernels: "Haswell", rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("b.json", { kernels: "Sandybridge", rows: [[1, 16, null, 1e-6, 1, 8]] }),
        entry("c.json", { kernels: "Haswell", rows: [[1, 32, null, 1e-6, 1, 8]] }),
        entry("d.json", { rows: [[1, 64, null, 1e-6, 1, 8]] })
      ]);
      eq(m.identities.length, 1, "the kernels do not split a series");
      eq(m.identities[0].kernels, ["Haswell", "Sandybridge"], "a series lists each kernel path its files ran, once");
    });

    /* ---- Kokkos Kernels' own kernels or a TPL (#370) ---- */

    test("kokkos path", function () {
      var none = "Kokkos Kernels 5.3.1, Kokkos 5.3.1, OpenMP, no TPL";
      var tpl = "Kokkos Kernels 5.3.1, Kokkos 5.3.1, OpenMP, TPL BLAS (OpenBLAS 0.3.26)";
      function kk(file, blas, path, n) {
        return entry(file, { backend: "kokkos-kernels", blas: blas, path: path, routine: "dgemm",
                             dim1Label: "Matrix dim1 (M=K)", dim2Label: "Matrix dim2 (N)",
                             rows: [[1, n, n, 1e-5, 10]] });
      }
      var m = R.buildModel([
        kk("native.json", none, "native", 64),
        kk("tpl.json", tpl, "via OpenBLAS 0.3.26", 64),
        kk("back.json", tpl, "native", 64),
        kk("mixed.json", tpl, "native and via OpenBLAS 0.3.26", 64),
        entry("openblas.json", { routine: "dgemm", dim1Label: "Matrix dim1 (M=K)", dim2Label: "Matrix dim2 (N)",
                                 rows: [[1, 64, 64, 1e-5, 10]] })
      ]);
      eq(m.identities.length, 5, "each path is a series of its own, never merged with another");
      eq(names(m.identities).slice().sort(), [
        "kokkos-kernels · native and via OpenBLAS 0.3.26",
        "kokkos-kernels · native · " + tpl,
        "kokkos-kernels · native · " + none,
        "kokkos-kernels · via OpenBLAS 0.3.26",
        "openblas"
      ], "named after the path, and the build where one path ran in two");
      var history = [];
      ["5.1.0", "5.2.0", "5.3.1"].forEach(function (v, i) {
        var kokkos = "Kokkos Kernels " + v + ", Kokkos " + v + ", OpenMP, ";
        history.push(kk("n" + i + ".json", kokkos + "no TPL", "native", 64));
        history.push(kk("t" + i + ".json", kokkos + "TPL BLAS (OpenBLAS 0.3.26)", "via OpenBLAS 0.3.26", 64));
      });
      eq(R.historyGroups(R.buildModel(history).identities).map(function (g) {
        return g[0].path + " " + g.length;
      }).sort(), ["native 3", "via OpenBLAS 0.3.26 3"], "each path has a history of its own across versions");
      eq(R.buildModel([kk("a.json", tpl, "via OpenBLAS 0.3.26", 64), kk("b.json", tpl, "via OpenBLAS 0.3.26", 128)])
           .identities.length, 1, "one path's files make one series");
    });

    /* ---- --cache cold (#160) ---- */

    test("cache", function () {
      var m = R.buildModel([
        entry("old.json", { rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("hot.json", { run: { cache: "hot" }, rows: [[1, 16, null, 1e-6, 1, 8]] }),
        entry("cold.json", { run: { cache: "cold" }, rows: [[1, 8, null, 2e-6, 1, 4]] })
      ]);
      eq(m.identities.map(function (id) { return id.name; }), ["openblas", "openblas · cold cache"],
         "a cold run is its own series, named so; a hot one keeps the plain name");
      eq(byName(m, "openblas").files, ["old.json", "hot.json"],
         "files without a run block (before 1.8) merge with hot ones");

      m = R.buildModel([
        entry("old.json", gemm({ rows: [[1, 8, 8, 1e-6, 1, null]] })),
        entry("zero.json", gemm({ run: { ld_pad: 0 }, rows: [[1, 16, 16, 1e-6, 1, null]] })),
        entry("pad.json", gemm({ run: { ld_pad: 8 }, rows: [[1, 8, 8, 2e-6, 1, null]] }))
      ]);
      eq(m.identities.map(function (id) { return id.name; }), ["openblas", "openblas · ld + 8"],
         "--ld-pad (#163): a padded run is its own series, named so");
      eq(byName(m, "openblas").files, ["old.json", "zero.json"], "files without a padding merge with unpadded ones");
    });

    /* ---- --fill (#335) ---- */

    test("fill", function () {
      var m = R.buildModel([
        entry("old.json", { rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("pattern.json", { run: { fill: "pattern" }, rows: [[1, 16, null, 1e-6, 1, 8]] }),
        entry("sub.json", { run: { fill: "subnormal" }, rows: [[1, 8, null, 2e-4, 1, 4]] }),
        entry("zero.json", { run: { fill: "zero", cache: "cold" }, rows: [[1, 8, null, 1e-6, 1, 4]] })
      ]);
      eq(m.identities.map(function (id) { return id.name; }),
         ["openblas", "openblas · cold cache · zero fill", "openblas · subnormal fill"],
         "another fill is its own series, named so; the pattern keeps the plain name");
      eq(byName(m, "openblas").files, ["old.json", "pattern.json"],
         "files without a fill (before 1.11) merge with the pattern's");
    });

    /* ---- --input (#336) ---- */

    test("input files", function () {
      var a = { A: { file: "a.mtx", sha256: "aa" }, B: { file: "b.mtx", sha256: "bb" } };
      var c = { A: { file: "a.mtx", sha256: "cc" }, B: { file: "b.mtx", sha256: "bb" } };
      var m = R.buildModel([
        entry("fill.json", { rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("one.json", { run: { inputs: [a] }, rows: [[1, 3, null, 1e-6, 1, 8]] }),
        entry("again.json", { run: { inputs: [{ B: a.B, A: a.A }] }, rows: [[2, 3, null, 1e-6, 1, 8]] }),
        entry("other.json", { run: { inputs: [c] }, rows: [[1, 3, null, 1e-6, 1, 8]] })
      ]);
      eq(m.identities.length, 3, "operands from other files are another series, the fill's a third");
      eq(byName(m, "openblas").files, ["fill.json"], "the fill's series keeps the plain name");
      var named = m.identities.filter(function (id) { return id.inputs; });
      eq(named.map(function (id) { return /^openblas · files [0-9a-f]{8}$/.test(id.name); }), [true, true],
         "a series from files is named by a hash of them");
      eq(named.map(function (id) { return id.files.length; }).sort(), [1, 2],
         "the same files, in either order of their operands, make one series");

      /* Two sets a run (#358): of other sizes, a curve; of the same size,
       * a series each, neither point taken for the other's duplicate. */
      var x = { X: { file: "x.mtx", sha256: "11" } }, y = { X: { file: "y.mtx", sha256: "22" } };
      m = R.buildModel([
        entry("sweep.json", { run: { inputs: [x, y] },
                              rows: [[1, 3, null, 1e-6, 1, 8, undefined, 0], [1, 5, null, 2e-6, 1, 8, undefined, 1]] })
      ]);
      eq(m.identities.length, 1, "two sets of other sizes: one series");
      eq(R.pointsOf(m.routines[0].seriesOrder[0]).length, 2, "two sets of other sizes: a point each, a curve");
      m = R.buildModel([
        entry("same.json", { run: { inputs: [x, y] },
                             rows: [[1, 3, null, 1e-6, 1, 8, undefined, 0], [1, 3, null, 2e-6, 1, 8, undefined, 1]] })
      ]);
      var rt = m.routines[0];
      eq(m.identities.length, 2, "two sets of the same size: a series each");
      eq(rt.duplicates.length, 0, "two sets of the same size: neither a duplicate of the other");
      eq(rt.seriesOrder.map(function (sr) { return R.pointsOf(sr)[0].time; }), [1e-6, 2e-6],
         "two sets of the same size: each its own time");
      eq(m.identities[0].files, ["same.json"], "and each series names the file");
    });

    /* ---- Inputs of another type (#322) ---- */

    test("types", function () {
      var m = R.buildModel([
        entry("sb.json", gemm({ routine: "sbgemm", types: { inputs: "bf16", accumulator: "fp32" },
                                peakGflops: 300, rows: [[1, 64, 64, 1, 30, null]] })),
        entry("s.json", gemm({ routine: "sgemm", rows: [[1, 64, 64, 1, 20, null]] }))
      ]);
      var sb = routine(m, "sbgemm"), sg = routine(m, "sgemm");
      eq(sb.types, "bf16 into fp32", "a bf16 GEMM's section knows its types");
      eq(sg.types, undefined, "sgemm's has none");
      eq(R.peakOf(sb, sb.seriesOrder[0], { gflops: 50, gbs: 0 }).gflops, 300,
         "bmb_report's peak, double precision's, is not a bf16 one: the results' own is taken");
      eq(R.peakOf(sg, sg.seriesOrder[0], { gflops: 50, gbs: 0 }).gflops, 100,
         "sgemm's is bmb_report's, twice");
    });

    /* ---- --star (#173) ---- */

    test("star", function () {
      var m = R.buildModel([
        entry("threads.json", { run: { cache: "hot" }, rows: [[4, 4096, null, 1e-6, 32, 256]] }),
        entry("star.json", { run: { cache: "hot", star: { cpus: "0,2,4,6" } }, rows: [[4, 4096, null, 1e-6, 30, 240]] })
      ]);
      eq(m.identities.map(function (id) { return id.name; }), ["openblas", "openblas · star"],
         "a run of instances is its own series, named so, beside threads at the same count");
      eq(routine(m, "ddot").seriesOrder.length, 2, "and a curve of its own at that count");
      eq(R.runText({ star: { cpus: "0,2,4,6" } }), "star: an instance a core, on the first of CPUs 0,2,4,6",
         "the Run column says the instances' CPUs");
      var p = R.pointsOf(routine(m, "ddot").seriesOrder[1])[0];
      eq(R.percentOfPeak(p, { gflops: 10 }), 75, "its rate, the instances' sum, is judged by as many cores' peak");
    });

    /* ---- The CPU frequency (#3) ---- */

    test("frequency", function () {
      eq(R.frequencyText({ governor: "performance", turbo: false }), "performance, turbo off", "frequency: governor and turbo");
      eq(R.frequencyText({ governor: "performance/schedutil" }), "performance/schedutil", "frequency: governors that differ, turbo unknown");
      eq(R.frequencyText({ turbo: true }), "turbo on", "frequency: turbo alone");
      eq(R.frequencyText({ cpu: "X" }), "", "frequency: a machine that exposed neither");

      var m = R.buildModel([
        entry("a.json", { governor: "performance", turbo: false, rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("b.json", { governor: "powersave", turbo: true, rows: [[1, 16, null, 1e-6, 1, 8]] }),
        entry("c.json", { governor: "performance", turbo: false, rows: [[1, 32, null, 1e-6, 1, 8]] }),
        entry("d.json", { backend: "blis", blas: "", rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("e.json", { backend: "netlib", blas: "", turbo: true, rows: [[1, 8, null, 1e-6, 1, 8]] })
      ]);
      eq(m.identities.map(function (id) { return id.frequencies.join("; "); }),
         ["performance, turbo off; powersave, turbo on", "", "turbo on"],
         "a series lists each condition its files ran under, once; none when no file recorded one");
      eq(m.identities.length, 3, "the frequency does not split a series: files from older versions still merge");
      eq(R.anyFrequency(m.identities), true, "the Frequency column appears once some file recorded one");

      m = R.buildModel([entry("a.json", { rows: [[1, 8, null, 1e-6, 1, 8]] })]);
      eq(R.anyFrequency(m.identities), false, "and not before: a report of older results gets no empty column");
    });

    /* ---- How a run was made (#161) ---- */

    test("run", function () {
      var full = { command: ["bmb_ddot", "-v", "8"], warmup: 1, iterations: 10, align: 64, compiler: "gcc 13.3.0",
                   cflags: "-O2", cpus_allowed: "0-3",
                   environment: { OMP_PROC_BIND: "close", OMP_PLACES: "cores" } };
      var bare = { command: [], warmup: 0, iterations: 1, batch: 50, compiler: "gcc 13.3.0", cflags: "",
                   environment: {} };
      eq(R.runText(full), "10 samples, 1 warm-up call · aligned to 64 bytes · gcc 13.3.0 -O2 · CPUs 0-3 · OMP_PROC_BIND=close · OMP_PLACES=cores",
         "run: samples, warm-up, alignment, compiler and flags, affinity, variables in the order written");
      eq(R.runText(bare), "1 sample, 0 warm-up calls, batches of 50 calls · gcc 13.3.0",
         "run: -b, no flags, no affinity, no variable");
      eq(R.runText(undefined), "", "run: a file from before the run block");
      eq(R.runText({ warmup: 1, warmup_time: 0.2, iterations: 10, min_time: 0.5, max_spread: 2, max_time: 10 }),
         "10 samples or more, for 0.5 s and an IQR of 2 %, at most 10 s, 0.2 s and 1 warm-up call",
         "run: the warm-up time and the sampling targets (#164)");
      eq(R.runText({ warmup: 0, warmup_time: 0, iterations: 3, min_time: 0.1, max_spread: 0, max_time: 10 }),
         "3 samples or more, for 0.1 s, at most 10 s, 0 warm-up calls",
         "run: -T alone, no warm-up time");
      eq([R.commandText(full), R.commandText(undefined)], ["bmb_ddot -v 8", ""], "the command line, for the tooltip");

      var m = R.buildModel([
        entry("a.json", { run: full, rows: [[1, 8, null, 1e-6, 1, 8]] }),
        entry("b.json", { run: bare, rows: [[1, 16, null, 1e-6, 1, 8]] }),
        entry("c.json", { run: full, rows: [[1, 32, null, 1e-6, 1, 8]] }),
        entry("d.json", { backend: "blis", blas: "", rows: [[1, 8, null, 1e-6, 1, 8]] })
      ]);
      eq(m.identities.map(function (id) { return id.runs.length; }), [2, 0],
         "a series lists each way its files were run, once; none for files from before the run block");
      eq(m.identities[0].commands, ["bmb_ddot -v 8"], "a command line given once, the empty one left out");
      eq(R.anyRun(m.identities), true, "the Run column appears once some file has a run block");
      m = R.buildModel([entry("a.json", { rows: [[1, 8, null, 1e-6, 1, 8]] })]);
      eq(R.anyRun(m.identities), false, "and not before");

      var p = { time: 0.5, gflops: 10, q3: 1, mean: 2 };
      eq(R.bandOf(p, "gflops", false), { y2: 5, kind: "quartile", extra: null },
         "band: down to the rate at the third quartile, ahead of the mean");
      eq(R.bandOf({ time: 0.5, gflops: 10, mean: 2 }, "gflops", false), { y2: 2.5, kind: "mean", extra: null },
         "band: down to the mean in a file from before the quartiles");
      eq(R.bandOf({ time: 1e-6, gflops: 10 }, "gflops", false), null, "band: none without either");
      eq(R.bandOf({ time: 1e-6, gflops: 10, q3: 2e-6, runs: [{ time: 1e-6, gflops: 10 }, { time: 2e-6, gflops: 5 }] }, "gflops", true),
         { y2: 5, kind: "runs", extra: "2 runs: median 7.50, slowest 5.00" },
         "band: down to the slowest run when the point was measured more than once");
    });

    /* ---- The peak (#251) ---- */

    test("peak", function () {
      eq(["sgemm", "dgemm", "cgemm", "zgemm", "scasum", "dznrm2", "isamax", "idamax", "icamax", "izamax"].map(R.singlePrecision),
         [true, false, true, false, true, false, true, false, true, false],
         "the precision from the routine's name: s, c and sc single; d, z and dz double; i?amax by its second letter");

      var m = R.buildModel([
        entry("d.json", { routine: "daxpy", peakGflops: 32, peakGbs: 40,
                          rows: [[1, 1000, null, 1, 2, 24], [1, 100000, null, 1, 1, 12], [2, 1000, null, 1, 4, 48]] }),
        entry("s.json", { routine: "sdot", rows: [[1, 1000, null, 1, 2, 8]] }),
        entry("c.json", { routine: "dcopy", peakGbs: 40, rows: [[1, 8, null, 1, null, 8]] })
      ]);
      var rt = function (name) { return m.routines.filter(function (r) { return r.name === name; })[0]; };
      var axpy = rt("daxpy"), dot = rt("sdot"), copy = rt("dcopy");
      var none = { gflops: 0, gbs: 0 };

      eq(R.peakOf(axpy, axpy.seriesOrder[0], none), { gflops: 32, gbs: 40, gflopsFrom: "results", gbsFrom: "results" },
         "the peak the results carry");
      eq(R.peakOf(dot, dot.seriesOrder[0], none), { gflops: null, gbs: null, gflopsFrom: null, gbsFrom: null },
         "no peak: none");
      eq(R.peakOf(axpy, axpy.seriesOrder[0], { gflops: 16, gbs: 0 }),
         { gflops: 16, gbs: 40, gflopsFrom: "bmb_report", gbsFrom: "results" },
         "bmb_report's peak overrides the results', each rate on its own");
      eq(R.peakOf(dot, dot.seriesOrder[0], { gflops: 16, gbs: 100 }).gflops, 32,
         "bmb_report's peak is double precision's: twice it in single");
      eq(R.peakText(dot, R.peakOf(dot, dot.seriesOrder[0], { gflops: 16, gbs: 100 })),
         "32.0 GFLOP/s a core, given to bmb_report (twice its double-precision figure); 100 GB/s, given to bmb_report",
         "the page says where the peak came from, and the doubling");

      near(R.percentOfPeak({ gflops: 16, threads: 2 }, { gflops: 32 }), 25, "a point's percentage of its thread count's cores' peak");
      eq(R.percentOfPeak({ gflops: 16, threads: 2 }, { gflops: null }), null, "no percentage without a peak");
      eq(R.percentOfPeak({ threads: 1 }, { gflops: 32 }), null, "nor for a point with no FLOPs");

      near(R.roofAt({ gbs: 40, gflops: 64 }, 0.5), 20, "under the ridge, the memory roof: bandwidth times intensity");
      near(R.roofAt({ gbs: 40, gflops: 64 }, 8), 64, "past it, the compute roof");
      near(R.roofAt({ gbs: 40, gflops: null }, 8), 320, "without a compute peak, the memory roof all the way");

      var rd = R.rooflineData(axpy, 1, none);
      eq(rd.series.length, 1, "a roofline for the series with a bandwidth");
      eq(rd.series[0].points.map(function (q) { return q.x; }), [2 / 24, 1 / 12],
         "each point at its GFLOP/s over its GB/s, the FLOPs a byte");
      eq(rd.roofs, [{ gbs: 40, gflops: 32 }], "at 1 thread, one core's peak");
      eq(R.rooflineData(axpy, 2, none).roofs, [{ gbs: 40, gflops: 64 }], "at 2 threads, two cores'");
      check(rd.x[0] < 1 / 12 && rd.x[1] >= 2 * 32 / 40, "the x range holds the points and the ridge, where the roofs meet");
      check(rd.y[0] <= 40 * rd.x[0] && rd.y[1] >= 32, "the y range holds the memory roof's start and the compute roof");
      eq(R.rooflineData(dot, 1, none), null, "no bandwidth, no roofline");
      eq(R.rooflineData(copy, 1, none), null, "no FLOPs (dcopy), no roofline");
      eq(R.rooflineData(dot, 1, { gflops: 0, gbs: 100 }).roofs, [{ gbs: 100, gflops: null }],
         "bmb_report's bandwidth alone: the memory roof alone");

      eq(R.decadeTicks(0.03, 30), [0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10, 20], "log ticks: 1, 2 and 5 times each power of ten");
      eq(R.decadeTicks(0.0004, 0.03).map(R.logTick), ["0.0005", "0.001", "0.002", "0.005", "0.01", "0.02"],
         "#290: below 0.01, a tick has its one significant figure, 0.005 no longer 0.01");
      eq([0.1, 2, 50, 200].map(R.logTick), ["0.10", "2.00", "50.0", "200"], "#290: from 0.01, as rates");
    });

    /* ---- The peak where it is used (#288) ---- */

    test("peak used", function () {
      var m = R.buildModel([
        entry("g.json", gemm({ peakGflops: 32, peakGbs: 40, rows: [[1, 64, 64, 1, 10, null]] })),
        entry("a.json", { routine: "daxpy", peakGflops: 32, peakGbs: 40, rows: [[1, 1000, null, 1, 2, 24]] }),
        entry("d.json", { routine: "ddot", peakGflops: 32, rows: [[1, 1000, null, 1, 2, 16]] }),
        entry("c.json", { routine: "dcopy", peakGflops: 32, peakGbs: 40, rows: [[1, 1000, null, 1, null, 16]] })
      ]);
      function used(name) {
        var rt = routine(m, name);
        return R.peakUsed(rt, R.peakOf(rt, rt.seriesOrder[0], { gflops: 0, gbs: 0 }));
      }
      eq([used("dgemm").gflops, used("dgemm").gbs], [32, null], "level 3 uses the FLOP peak, not the bandwidth");
      eq(R.peakText(routine(m, "dgemm"), used("dgemm")), "32.0 GFLOP/s a core, given in the results",
         "and level 3's note cites the FLOP peak alone");
      eq([used("daxpy").gflops, used("daxpy").gbs], [32, 40], "levels 1 and 2 use both, as the roofline's two roofs");
      eq([used("ddot").gflops, used("ddot").gbs], [null, null], "a FLOP peak without a bandwidth draws no roofline: none used");
      eq([used("dcopy").gflops, used("dcopy").gbs], [null, 40], "a routine with no FLOPs uses the bandwidth alone");
      eq(R.peakText(routine(m, "dcopy"), used("dcopy")), "40.0 GB/s, given in the results",
         "and its note cites the bandwidth alone");
    });

    /* ---- Formatting ---- */

    test("formatting", function () {
      eq(R.cpuName("implementer 0x41, part 0xd49"), "Arm Neoverse-N2", "decision 4: known aarch64 codes are named for display");
      eq(R.cpuName("implementer 0x41, part 0xfff"), "implementer 0x41, part 0xfff", "decision 4: unknown codes are shown raw");
      eq(R.cpuName(""), "unknown CPU", "an unknown CPU says so");
      eq([R.plural(1, "thread"), R.plural(2, "thread"), R.plural(2, "series")], ["1 thread", "2 threads", "2 series"], "plurals");
      eq([R.fmtSize(1000), R.fmtSize(16384), R.fmtSize(2097152)], ["1,000", "16K", "2M"], "sizes in binary suffixes when exact");
      eq([R.fmtBytes(49152), R.fmtBytes(12582912)], ["48K", "12M"], "cache sizes");
      eq([R.fmtRate(123.4), R.fmtRate(12.34), R.fmtRate(1.234)], ["123", "12.3", "1.23"], "rates to three figures");
      eq([R.fmtTime(1.5e-8), R.fmtTime(2e-5), R.fmtTime(0.25)], ["15.0 ns", "20.00 µs", "250.00 ms"], "times");

      var m = R.buildModel([entry("c.json", { routine: "dcopy", rows: [[1, 8, null, 1, null, 8]] })]);
      eq(R.metricField(m.routines[0]), "gbs", "dcopy, which does no arithmetic, is judged by GB/s");
    });
  }

  var summary = failures ? failures + " check(s) failed" : "all " + lines.length + " checks passed";
  var pre = document.createElement("pre");
  pre.id = "bmb-test-results";
  pre.textContent = lines.join("\n") + "\n" + summary + "\n";
  document.body.appendChild(pre);
})();
