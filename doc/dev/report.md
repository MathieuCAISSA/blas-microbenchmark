# The report

How `bmb_report` and its page are built and tested, and `bmb_suite`
and `bmb_mcp`, which run the benchmarks for it. Start at
[AGENTS.md](../../AGENTS.md).

`bmb_report results/*.json > report.html` turns any number of JSON results
(or `bmb_report results/`, every one under a directory, #253) into one
HTML page of charts (#1). The page must open from `file://` with
no network, so everything is inside it: data, styles, script, nothing
fetched. `test_bmb_report.sh` enforces that, among other things, by
refusing any external `src`/`href`.

**How it is built.** `src/report/bmb_report.sh` is a POSIX sh script with
two marker lines; `make` runs `assemble.awk`, which splits `report.html` at
its `<!-- @BMB_RESULTS@ -->` line and puts each half in place of a marker,
inside a *quoted* here-document. The template is therefore copied byte for
byte, with no shell expansion at all — and must never contain a line equal
to `BMB_REPORT_HEAD` or `BMB_REPORT_TAIL`, which would end the
here-document early (`assemble.awk` refuses to build if it does). Edit
`report.html` freely otherwise; re-run `make` and the installed command
picks it up.

**What it accepts** is decision 5 of #1: results of the same major version
as the report itself, which `assemble.awk` takes from `PACKAGE_VERSION`.
Everything else is refused *before* anything is written, with the file name
and the reason, because a page silently missing one backend would be read
as complete. That is also why `main` carries a `-dev` version between
releases (`1.2.0-dev` after 1.1.0): its own results have to be accepted by its own
report. `src/report/fixtures/` holds files in each refused format, laid out
exactly as those versions wrote them — taken from the git history, not
from memory. Current-format input is never a fixture: the test generates it
by running the benchmarks, so it cannot fall out of date.

The script checks files line by line rather than parsing JSON. That holds
because the benchmarks write them — one field per line, fixed indentation —
so any change to the JSON layout in `bmb_print.c` has to keep
`check_file()` in step.

Data goes into the page as one `<script type="application/json">` block per
file, with every `</` turned into `<\/` (the same character to JSON) so
that a `</script>` inside a label cannot close its element. Each block is
parsed on its own, so one bad file cannot take the others down with it.

## bmb_suite

`src/suite/bmb_suite.sh` runs the benchmarks one after the other into a
directory that `bmb_report` takes whole (#254). `make` substitutes the
version and `$(pkglibexecdir)`, where an installed `bmb_suite` finds the
benchmarks; one beside a `Makefile` with `../c/level1` next to it is in
a build tree, and runs that tree's. Its list of routines, with their
levels and precisions, is written by `src/c/routines.sh`. The profiles
`quick` and `full` are in the script, and `bmb_suite(1)` shows them:
`test_man_content.sh` holds the two to the same lines.

It only runs the benchmarks and says how each went: what a result
holds is theirs and `bmb_report`'s to check. `test_bmb_suite.sh` runs
the whole suite at tiny sizes, then the report on it; the cases a real
suite cannot give (an install's layout, a benchmark missing, failing
or skipping) run on stand-in trees of shell scripts.

With `--blas <name>=<suite>` (#255), it runs each suite in turn, the
selection, profile and options the same; everything about every suite
is checked before anything runs, its backend among it, read from
`--version`. A result is then checked to record that backend
(`"backend": ...` on its own line, as `bmb_print.c` writes it): the
one check of a result's content `bmb_suite` makes, since a file of
another library would be a series under the wrong name. Each benchmark
gets `--label <name>`, which the report adds to a series' name only
between series of the same backend: `test_bmb_suite.sh` gives the
build tree twice, under two names, for that.

`--blas flexiblas:<name>,...` (#256) is bmb_suite's own suite once a
library, with `FLEXIBLAS=<name>`. FlexiBLAS loads its default for a name
it does not know, rather than fail, so the name is checked through the
backend `--version` gives, `flexiblas/` and the name in lower case (as
`bmb_build_backend_name()` writes it), before anything runs. The
stand-in FlexiBLAS of `test_bmb_suite.sh` is a script that answers so;
the `flexiblas` CI job runs the real one.

## bmb_mcp

`src/mcp/bmb_mcp.py` is an MCP server (#262): an agent's client starts
it and talks to it on stdio, JSON-RPC 2.0 a line (`initialize`,
`tools/list`, `tools/call`, `ping`). Python 3, standard library only,
so that it runs wherever Python does; `make` substitutes the version
and `$(pkglibexecdir)`, and it finds the benchmarks, `bmb_suite` and
`bmb_report` as `bmb_suite` does: a build tree's, or those installed
with it. Its list of routines, with each one's sizes and family, is
written by `src/c/routines.sh`.

Its tools take fields, never a command line, and map each to the long
option it stands for (`FLAGS`). Everything is checked before a run,
with a message an agent can act on: the arguments, by running the
benchmark under `BMB_COUNTS` first, which parses them as a run would and
counts each point's operands without allocating; the largest point
against the memory limit (a quarter of `MemAvailable` by default); the
thread counts against the CPUs the process may use; every path inside
the results directory, with no result overwritten. A run is stopped at
the time cap. A failed benchmark is the tool's error, not the server's.

`test_bmb_mcp.sh` drives it through stdin: every tool on the build tree
at tiny sizes, each refusal, and the memory limit, the time cap and a
wrong result from servers of their own, their limits lowered rather
than the sizes raised, so that a broken check still runs something
small. The `openblas` job starts the installed one and runs a benchmark
through it.

## The page

All of it is in `report.html`: plain JavaScript and SVG, no library, in
keeping with "nothing fetched". The decisions it implements are #1's, and
the code points at them; the ones easiest to break by accident:

- **A series is routine + backend + BLAS string + CPU + label + storage
  order + cache + fill + input files + padding + arguments + star mode +
  path (Kokkos Kernels' own kernels or its TPL's library, #370).**
  The input files are every set's SHA-256s, in order (`inputsKey`): a
  run's sets make one curve, unless two have the same size, when each
  set is a series of its own (`perSet`, #358). Files sharing one merge; a duplicate point keeps the fastest
  and is reported. A file with no `layout` (vector routines, results from
  before 1.4) counts as row-major, so a library keeps one series, one
  colour, across its routines; a column-major one is named
  "column-major". AOCL-BLAS's BLAS string ends with the day the library
  was built ("AOCL-BLAS 5.3.2 Build 20261015"), which is left out of the
  key (`blasKey`), so that two builds of one release are one series
  (#66).
  The frequency governor and turbo are shown, not part of the key, so
  that older files still merge (see
  [backends.md](backends.md)); so is the run block (#161), the Run
  column (`runText`), with the command lines in its tooltip. Its cache
  is the exception (#160): a cold run measures something else than a hot
  one, so it is part of the key and of the history's, and a file without
  it counts as hot; so is its `ld_pad` (#163), a storage of its own as
  the layout is, 0 in a file without it. Its alignment is not: the
  default changed from whatever `malloc` gave to 64 bytes in 1.8.0, and
  a key on it would cut every library's history there. The routine's
  arguments other than the defaults (#221, and the batch's, #159) are
  part of both keys too (`variantText`), a file without them counting as
  the defaults; a GEMM run with `-K` is a section per K (`routineFor`),
  and a sweep of K alone at one M x N, whose sections would each hold
  one size, one section charted against K (`kSweep`, #284): each point
  drawn at its K, its runs keeping their dimensions for the raw data.
- **The section order** is by level, then operation, then precision
  s, d, c, z, the operation and precision taken from `routines.txt`
  (`FAMILY`, written by `routines.sh` beside `LEVEL`): scasum is asum's,
  isamax iamax's (#269). A routine not in it sorts by its name.
- **Repeated runs (#4).** Every measurement of a point is kept in its
  `runs`; the curve still goes through the fastest, as the benchmark
  reports the fastest sample. The band of
  a series with repeated runs goes from the fastest run to the slowest,
  and takes the place of the samples' band (`bandOf`): fastest sample
  to the third quartile (#161), or to the mean in a file from before the
  quartiles measured with `-s`. The raw data has a row per run.
- **History (#9)**, decided with the user over a separate comparison
  command: series of one library that differ only by version (backend,
  CPU, label, storage order, cache, fill, input files, padding and
  arguments alike;
  `historyGroups`), three or more
  of them, two being the comparison chart's. A label that names the
  version, as `bmb_suite --blas openblas-0.3.26=...` gives one, counts
  without it (#287): the names a suite gives make one history, not one
  each. Ordered by the first dotted
  number of the version string (`versionOf`, compared number by number,
  so 0.3.9 before 0.3.26), then by the date first measured. At the
  page's thread count, the largest size every version measured. Each
  version is tested against the one before with `noiseVerdict`;
  "slower" is written above a regression, in ink, not in the series'
  colour. The line wears the newest version's colour.
- **Beyond noise is a Mann-Whitney U test**, two-sided, at p < 0.05, on
  the runs' times of the series and of the reference at that point
  (`noiseVerdict`); the user chose it over a range overlap and a fixed
  threshold. It assumes no distribution, which timings, skewed by
  interruptions, do not follow. Exact by counting the splits of the
  pooled ranks up to 20000 of them, normal approximation beyond. A point
  within the noise is hollow. With too few runs for any outcome to reach
  0.05 (`minP`: 3 against 3 gives 0.1) the verdict is "few", drawn as
  before and said in a note: never call a difference noise when nothing
  could have shown otherwise. The p-values in `test_report.js` were
  checked against an independent count in Python.
- **Colours are assigned once per page**, in a fixed order with OpenBLAS
  first, so a series keeps its colour in every chart and under every
  selector. Never assign them per chart or by rank. The palette is the
  dataviz skill's reference palette, light and dark, used as validated —
  if you change a hue, re-run its validator rather than eyeballing it.
- **One y axis per chart.** GB/s is a second chart, not a second scale.
- **The peak (#168, #251)** is given, never estimated: a series' from
  its results (`peak_gflops_per_core`, `peak_gbs`, #249), or
  `bmb_report --peak-gflops/--peak-gbs` for every series, overriding
  them, its FLOP rate double precision's and twice it in single
  (`peakOf`, `singlePrecision`). A core's, so a run at t threads is
  judged by t times it. Level 3 gets a line at it on the GFLOP/s chart,
  in the same unit, so still one axis, and a percentage in the tooltip
  and the raw data; levels 1 and 2 a roofline (`rooflineData`,
  `rooflineChart`): intensity as the point's GFLOP/s over its GB/s, so
  no count is recomputed in the page, log scales, the ridge kept inside
  the x range; a routine with no FLOPs, a line at the bandwidth on its
  GB/s chart. Each routine's section says the peak its charts use and
  where it came from (`peakUsed`, #288), and the percentage of the peak
  is level 3's alone, in the tooltip and the raw data.
- **Anything from a result file reaches the DOM through `textContent`**,
  never `innerHTML`: a label is whatever someone typed.
- **Charts draw at the width they get** and redraw on resize, rather than
  scaling an SVG `viewBox`, so text stays at its real size.

## Testing the page

Two tests run the page in a real browser, through `browser.sh`, which both
source:

- `test_bmb_report_render.sh` generates input meant to trigger every chart
  and checks each one drew.
- `test_bmb_report_js.sh` runs `test_report.js`, the unit tests of the
  page's logic, which pin #1's decisions one check each (merging, fastest
  duplicate, names, colour slots, the reference, default threads, slices,
  ratios, thread scaling, the heatmap, cache markers, formatting).

**The model and the view are split for that.** Everything in `report.html`
from `buildModel` to the line before `window.bmbReport` is pure — it takes
results and returns numbers, never touches the DOM — and is exported on
`window.bmbReport`. The `...Chart` functions only draw what the matching
`...Data` function computed. Keep it that way: a decision made inside a
drawing function cannot be unit-tested, only eyeballed. The harness pastes
`test_report.js` after the page's script in a real report, so the tests
exercise the shipped code; the results come back in a `<pre
id="bmb-test-results">` read from the DOM. `test_report.js` must not
contain `</` (it would close the `<script>` it is pasted into), and the
harness refuses it if it does.

**Browsers.** The Chromium-based ones — Chrome, Chromium, Edge — print
the rendered DOM with `--dump-dom`. Firefox has no such flag, so
`browser.sh` drives it over WebDriver: geckodriver plus `curl`, and a
small awk decoder for the JSON string the DOM comes back in. Left to
itself, `browser.sh` takes the first of Chrome, Chromium and Edge it finds,
then Firefox if geckodriver is there too; with none, the tests SKIP.
`BMB_BROWSER=…` picks one (`firefox`, `microsoft-edge`, a path…);
`BMB_GECKODRIVER=…` points at a geckodriver that is not on `$PATH`.

| Browser | CI | Locally |
|---|---|---|
| Chrome | the x86 jobs (`openblas`, `blis`, `aocl`, `netlib`, `mkl`, `kokkos-kernels`, `ilp64`, `sanitizers`, `coverage`) | found on its own |
| Firefox | `browsers` job | `BMB_BROWSER=firefox make check` |
| Edge | `browsers` job | `BMB_BROWSER=microsoft-edge make check` |

The `openblas` and `browsers` jobs fail if the tests skipped. Run them in
Firefox before a release: it is the browser the README tells users to
open the page with, and the one most likely to differ.

Under WSL, a browser installed on the Windows side does not count: it
cannot open the `file:///home/…` pages the tests write, and WSL cannot
reach the Windows `localhost` that geckodriver listens on. Install the
Linux packages inside WSL (Chrome's `.deb`; Firefox from Mozilla's APT
repository — not Ubuntu's snap, which geckodriver handles badly — and the
geckodriver release tarball).

Things that took false passes to learn, so keep them:

- **Only look inside what the page rendered.** The serialised DOM also
  holds the page's own script, whose source contains every chart title
  verbatim (and `test_report.js`'s own source): grepping the whole document
  passes even when nothing drew. The render test reads only `<main>`, and
  `test_report.js` never spells its results tag in a comment.
- **Extract with awk, not a `sed` range.** The page builds `<main>` in one
  go, so it opens and closes on one line, and a `sed` range only looks for
  its end from the next line — it ran on through the script to the end of
  the file. Likewise the results tag shares a line with whatever precedes
  it and with the first check: strip up to the tag, or a failing first
  check goes unseen.
- **Strip carriage returns** before matching: a Windows browser ends its
  lines with them, and `$` then never matches.

The render test was checked against a page whose script throws on its
first line, and against one that never draws the heatmap; the JS test
against a missing export, a syntax error, a throwing function, a failing
first check, and wrong decisions (slowest duplicate kept, OpenBLAS not
first, ratio ticks never pruned). All fail. To look at a page rather than
test it, render a screenshot — `chrome --headless=new --screenshot=out.png
--window-size=1280,3000 file://$PWD/report.html`, or `firefox --headless
--screenshot out.png file://$PWD/report.html` — and do look, in light and
dark: the tests prove the charts exist and the numbers behind them are
right, not that they are readable.

## The README's images

`doc/images/` holds the screenshots of a report shown by the README (the
six charts) and by the site (those, the summary, the raw data table,
and two charts of repeated runs), each in light and dark (`<picture>`
picks one by the reader's theme). They are real results, made by the
commands in the README's report section, and `doc/screenshots.sh`
captures them from the report those produce. Run `bmb_report` from the
directory holding `results/`, so the file names the summary and the raw
data show are `results/...`, not the paths of your machine:

```bash
cd somewhere && bmb_report --peak-gflops 76.8 --peak-gbs 120 results/*.json > report.html
doc/screenshots.sh report.html path/to/doc/images
```

The repeated runs' two (`noise-band`, `noise-ratio`) come from a report
of their own, so that the README's charts stay those of one run: the
README's ddot command, four times with each library, each run into its
own file. Name them on the command line to capture only them:

```bash
for i in 1 2 3 4; do
    bmb_ddot -v 1024:16777216 -o results/ddot-openblas-$i.json   # and the same under BLIS
done
bmb_report results/*.json > report.html
doc/screenshots.sh report.html path/to/doc/images noise-band noise-ratio
```

It drives Firefox over WebDriver and screenshots each element on its own
at twice the CSS resolution, so nothing around it gets in; it opens the
raw data table and fades it out after its first rows. The
README shows the six as a 3×2 grid, so they need about the same
proportions: the heatmap, which spans a whole row of the page, is taken at
a narrower window than the line charts (the width is per chart, in
`SHOTS`). The `browsers` job runs it on every pull request, on a page of
tiny runs, so a chart it can no longer find fails there. Redo the
images whenever the page's look changes, and keep the README's commands,
and the machine and library versions it names, matching what produced
them.
