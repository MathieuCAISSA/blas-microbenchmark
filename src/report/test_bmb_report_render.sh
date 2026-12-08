#!/bin/sh
# Renders a report in a headless browser and checks that every chart drew.
#
# test_bmb_report.sh checks the command and the data it embeds, but not the
# page's own JavaScript: a typo there would pass it and ship a blank page.
# So this generates input meant to trigger each chart, lets a real browser
# run the page, and looks at the DOM it ends up with.
#
# It needs a browser (see browser.sh); without one it reports SKIP rather
# than failing. CI runs it in Chrome, Firefox and Edge.
set -e

T=render-test.d

fail() {
    echo "FAIL: $*"
    exit 1
}

. "${srcdir:-.}/browser.sh"
find_browser

# The page's thread scaling needs two thread counts, which a backend run
# on one thread refuses (a Kokkos without OpenMP, #367, BMB_ONE_THREAD).
# The page is the same whatever the backend: every other build renders it.
if grep -q '^#define BMB_ONE_THREAD 1$' ../../config.h; then
    echo "SKIP: this build runs on one thread, and the page's thread scaling needs two"
    exit 77
fi

rm -rf "$T"
mkdir "$T"

# One input per chart:
#  - ddot over a range: performance and bandwidth against size;
#  - dgemm twice, under two labels so they are two series, at two thread
#    counts: the comparison chart and thread scaling; one of them with
#    --verify and the other with -C, so the Verified columns show both,
#    and the other on the fake sysfs of the machine probe's tests, so the
#    Frequency column shows;
#  - dgemm four more times under a third label, so that series has
#    repeated runs: their band, and the noise test in the comparison;
#  - dgemm as three versions of the library (one run, its version string
#    rewritten, since one version is installed), each labelled with its
#    name as bmb_suite --blas labels it: the history (#287);
#  - dgemv as a grid, at one thread only: the heatmap; with a peak and
#    a bandwidth, its roofline (#251), as dgemm a's peak gives the level 3
#    peak line;
#  - dcopy, which does no arithmetic, with both peaks: the bandwidth as a
#    line on its GB/s chart, and only it in its note (#288);
#  - dgemm with K swept at one M x N, under a fifth label: one section,
#    charted against K (#284);
#  - dtbsv over N and its band's K: charted against N at one K (#286).
../c/level1/double/bmb_ddot -x 0 -i 1 -v 8:64 -o "$T/ddot.json" >/dev/null
../c/level3/double/bmb_dgemm -x 0 -i 1 -m 8:32 -t 1,2 --label a -c --peak-gflops 16 -o "$T/dgemm-a.json" >/dev/null
BMB_MACHINE_ROOT=${srcdir:-.}/../c/common/fixtures/machine/x86 \
    ../c/level3/double/bmb_dgemm -x 0 -i 1 -m 8:32 -t 1,2 --label b -C -o "$T/dgemm-b.json" >/dev/null
for i in 1 2 3 4; do
    ../c/level3/double/bmb_dgemm -x 0 -i 1 -m 8:32 -t 1,2 --label r -C -o "$T/dgemm-r$i.json" >/dev/null
done
../c/level3/double/bmb_dgemm -x 0 -i 1 -m 8:32 -t 1,2 --label h -o "$T/hist.json" >/dev/null
for v in 0.3.9 0.3.26 0.3.28; do
    # Netlib, NVPL and ArmPL record no version string: add one.
    sed -e '/^  "blas": /d' -e 's/^  "label": "h",$/  "label": "openblas-'"$v"'",/' -e '/^  "backend": /a\
  "blas": "OpenBLAS '"$v"' Haswell",' "$T/hist.json" >"$T/hist-$v.json"
    grep -q "^  \"label\": \"openblas-$v\",\$" "$T/hist-$v.json" || fail "hist-$v.json: the label was not rewritten"
done
rm "$T/hist.json"
../c/level2/double/bmb_dgemv -x 0 -i 1 -m 8:16 -M 8:16 --peak-gflops 16 --peak-gbs 20 -o "$T/dgemv.json" >/dev/null
../c/level1/double/bmb_dcopy -x 0 -i 1 -v 8:64 --peak-gflops 16 --peak-gbs 20 -o "$T/dcopy.json" >/dev/null
../c/level3/double/bmb_dgemm -x 0 -i 1 -m 16 -K 8,16,32 --label k -o "$T/dgemm-k.json" >/dev/null
../c/level2/double/bmb_dtbsv -x 0 -i 1 -m 16,32 -M 2,4 -o "$T/dtbsv.json" >/dev/null

./bmb_report "$T"/*.json >"$T/report.html"

render_dom "$T/report.html" "$T/dom.html"

# Only what the page *rendered*, inside <main>. The serialised DOM also
# carries the page's own script, whose source contains every chart title
# and error message verbatim: grepping the whole document would find them
# there and pass even if nothing had been drawn.
dom=$T/main.html
# awk, not a sed range: the page builds <main> in one go, so it opens and
# closes on the same line, and a sed range only looks for its end from the
# *next* line on -- it would run on through the script to the end.
awk '/<main id="bmb-report">/ { on = 1 } on { print } on && /<\/main>/ { exit }' "$T/dom.html" >"$dom"
test -s "$dom" || fail "no <main> element in the rendered page"

# The placeholder is replaced as the very first thing the script does, and
# everything after it builds the page: if it is still there, the script
# died before doing anything.
if grep -q 'Loading the results' "$dom"; then
    fail "the page script did not run"
fi
if grep -q 'could not be read' "$dom"; then
    fail "the page could not read one of the results"
fi

for title in 'Performance against size' 'Bandwidth against size' '[Cc]ompared with' \
             'Thread scaling' 'Shapes' 'Where the results came from' 'Raw data'; do
    grep -q "$title" "$dom" || fail "no \"$title\" in the rendered page"
    echo "ok   rendered: $title"
done

# At least one drawn line, and heatmap cells: a chart with a title but
# nothing in it would pass the checks above.
# One series verified, the others not: the provenance table and the raw
# data both get a Verified column, saying yes for that series.
test "$(grep -o '>Verified<' "$dom" | wc -l)" -ge 2 || fail "no Verified column in the provenance and raw data tables"
grep -q '<td>yes</td>' "$dom" || fail "the verified series is not shown as verified"
grep -q '<td>no</td>' "$dom" || fail "the series run with -C is not shown as unverified"
echo "ok   rendered: the Verified columns, for the series run with --verify"

grep -q 'version by version' "$dom" || fail "no history for the library measured as three versions"
grep -q '>0.3.9<' "$dom" && grep -q '>0.3.28<' "$dom" || fail "the history's axis does not name the versions"
echo "ok   rendered: the history of a library measured as three versions"

grep -q 'band: fastest to slowest run' "$dom" || fail "no run band for the series measured four times"
grep -q 'Mann-Whitney U' "$dom" || fail "the comparison chart does not say how its points were tested against noise"
rows=$(cat "$T"/*.json | grep -c '"thread_count"')
grep -q "Raw data ($rows rows)" "$dom" || fail "the raw data table does not have a row for each of the $rows runs"
echo "ok   rendered: repeated runs, their band, the noise test, and every run in the raw data"

grep -q '>Frequency<' "$dom" || fail "no Frequency column in the provenance table"
grep -q '<td>performance, turbo off</td>' "$dom" || fail "the series run on the x86 fixture shows no frequency"
echo "ok   rendered: the Frequency column, for the series that recorded one"

grep -q '>Run<' "$dom" || fail "no Run column in the provenance table"
grep -q '<td[^>]*>1 sample, 0.2 s and 0 warm-up calls · ' "$dom" || fail "the Run column does not say how the series were measured"
grep -q 'band: fastest sample to third quartile' "$dom" || fail "no quartile band for the series measured once"
echo "ok   rendered: the Run column, and the samples' band, for files with a run block"

# The peak (#251): dgemv's roofline, with its two roofs and a dot a size;
# dgemm a's peak line; each point's percentage of it in the raw data; and
# where each peak came from.
grep -q '<h3>Roofline</h3>' "$dom" || fail "no roofline for dgemv, given a peak and a bandwidth"
test "$(grep -o 'class="roof"' "$dom" | wc -l)" -ge 2 || fail "the roofline or the level 3 chart draws no roof"
grep -q 'memory roof 20.0 GB/s, compute roof 16.0 GFLOP/s' "$dom" || fail "the roofline does not give its roofs"
# The roof bends at the ridge, where the memory roof meets the compute
# roof: three points, not a slope straight to the end.
grep -E -q '<path d="M[^"L]*L[^"L]*L[^"L]*"[^>]*class="roof"' "$dom" || fail "the roofline's roof does not bend at the ridge"
grep -q '% of the roof</title>' "$dom" || fail "the roofline's dots do not say how far they are from the roof"
# At the thread count the page opens on: a core's 16 times that.
grep -E -q 'peak, (1 core: 16.0|2 cores: 32.0) GFLOP/s' "$dom" || fail "no peak line on dgemm a's performance chart"
grep -q '>% of peak<' "$dom" || fail "no % of peak column in the raw data"
grep -q 'Peak: 16.0 GFLOP/s a core, given in the results' "$dom" || fail "the page does not say where the peak came from"
echo "ok   rendered: the roofline, the peak line, the percentages, and where the peak came from"

# The peak where it is used (#288): dcopy's bandwidth as a line, its
# note without the FLOP peak it cannot use; a percentage of the peak in
# the raw data for level 3's rows only, though dgemv was given one too.
grep -q 'memory bandwidth: 20.0 GB/s' "$dom" || fail "no bandwidth line on dcopy's GB/s chart"
grep -q '<li>Peak: 20.0 GB/s, given in the results.</li>' "$dom" ||
    fail "dcopy's note does not give the bandwidth alone"
awk '{ gsub(/<\/tr>/, "&\n"); print }' "$dom" >"$T/rows"
grep '^<tr><td>dgemm</td>' "$T/rows" | grep -q '%</td>' || fail "no percentage of the peak in dgemm's raw data"
if grep '^<tr><td>dgemv</td>' "$T/rows" | grep -q '%</td>'; then
    fail "a percentage of the FLOP peak in dgemv's raw data"
fi
echo "ok   rendered: the peak only where the level uses it"

# K swept at one M x N (#284): one section, its chart against K, where a
# section per K would each say that only one size was measured.
grep -q '<section id="routine-dgemm-ksweep">' "$dom" || fail "no section for dgemm's K sweep"
grep -q '>dgemm, K at 16 × 16<' "$dom" || fail "the K sweep's section is not titled by its M x N"
grep -q 'axis-title">Matrix dim3 (K)<' "$dom" || fail "no chart against K"
if grep -q 'Only one size was measured' "$dom"; then
    fail "a section with only one size: the K sweep was not charted against K"
fi
echo "ok   rendered: K swept at one M x N, charted against K"

# A band (#286): against N at one K, not on a square diagonal it does
# not have, where it would have had a single point.
grep -q 'Matrix dim2 (K) = 4; the other K are in the heatmap' "$dom" || fail "dtbsv is not charted against N at one K"
if grep -q 'Only one size was measured' "$dom"; then
    fail "a section with only one size: the band was sliced as a square matrix"
fi
echo "ok   rendered: a band, against N at one K"

# The kernels the library chose (#162), beside it, where it says them.
if grep -q '^  "kernels": ' "$T/ddot.json"; then
    grep -q ' · kernels ' "$dom" || fail "the library's kernels are not shown beside it"
    echo "ok   rendered: the kernels the library chose"
else
    echo "note this library does not say which kernels it chose: nothing to show"
fi

# Navigation (#289): each routine's section is linked from its summary
# tile and from the table of contents, by level, and every link leads to
# a section that is there.
grep -o '<section id="routine-[a-z0-9-]*"' "$dom" | sed 's/.*id="//; s/"$//' | sort >"$T/sections"
test "$(wc -l <"$T/sections")" -ge 3 || fail "not the routine sections of ddot, dgemm and dgemv: $(cat "$T/sections")"
grep -o '<a class="card tile" href="#[^"]*"' "$dom" | sed 's/.*href="#//; s/"$//' | sort >"$T/tiles"
cmp -s "$T/tiles" "$T/sections" || fail "the summary's tiles do not each link to a section:
$(diff "$T/sections" "$T/tiles")"
sed -n 's/.*\(<nav class="toc"[^>]*>.*<\/nav>\).*/\1/p' "$dom" >"$T/toc"
test -s "$T/toc" || fail "no table of contents"
grep -o 'href="#[^"]*"' "$T/toc" | sed 's/.*href="#//; s/"$//' | sort >"$T/toc-links"
cmp -s "$T/toc-links" "$T/sections" || fail "the table of contents does not link to each section:
$(diff "$T/sections" "$T/toc-links")"
for l in 1 2 3; do
    grep -q "<strong>Level $l: </strong>" "$T/toc" || fail "the table of contents has no level $l"
done
echo "ok   rendered: each section linked from its tile and from the table of contents, by level"

grep -q 'class="line"' "$dom" || fail "no line was drawn"
grep -q 'class="cell"' "$dom" || fail "no heatmap cell was drawn"
echo "ok   lines and heatmap cells drawn"

# ---- a second page: what 1.9.0 added (#291) ----
# Arguments other than the defaults, a batch, a packed, a complex and a
# single-precision routine, and the peak given to bmb_report rather than
# the results: its FLOP rate doubled in single precision. A page of its
# own, since each argument makes a series and the first page has its
# eight colours already.
P=$T/p2
mkdir "$P"
../c/level3/complex16/bmb_zgemm -x 0 -i 1 -m 8:16 --trans CT -o "$P/zgemm.json" >/dev/null
../c/level3/single/bmb_sgemm -x 0 -i 1 -m 8:16 --batch-count 4 -o "$P/sgemm.json" >/dev/null
../c/level2/double/bmb_dspmv -x 0 -i 1 -m 8:32 -o "$P/dspmv.json" >/dev/null
../c/level2/complex/bmb_chemv -x 0 -i 1 -m 8:32 --uplo L -o "$P/chemv.json" >/dev/null
../c/level1/single/bmb_sdot -x 0 -i 1 -v 64:4096 -o "$P/sdot.json" >/dev/null
../c/level3/double/bmb_dgemm -x 0 -i 1 -m 8:32 -o "$P/dgemm.json" >/dev/null
./bmb_report --peak-gflops 16 --peak-gbs 20 "$P" >"$P/report.html"
render_dom "$P/report.html" "$P/dom.html"
awk '/<main id="bmb-report">/ { on = 1 } on { print } on && /<\/main>/ { exit }' "$P/dom.html" >"$P/main.html"
dom=$P/main.html
test -s "$dom" || fail "page 2: no <main> element"
if grep -q 'Loading the results\|could not be read\|Only one size was measured\|past eight series' "$dom"; then
    fail "page 2: the script did not run, a file was not read, a section drew nothing, or a series was not drawn"
fi
for r in zgemm sgemm dspmv chemv sdot dgemm; do
    grep -q "<section id=\"routine-$r\">" "$dom" || fail "page 2: no section for $r"
done
# A series is named after the library the job built with.
lib=$(sed -n 's/^  "backend": "\(.*\)",$/\1/p' "$P/zgemm.json")
test -n "$lib" || fail "page 2: zgemm.json records no backend"
for name in "$lib · trans CT" "$lib · batch count 4" "$lib · uplo L"; do
    grep -qF ">$name<" "$dom" || fail "page 2: no series named $name"
done
grep -q 'memory roof 20.0 GB/s, compute roof 32.0 GFLOP/s' "$dom" ||
    fail "page 2: sdot's roofline is not under bmb_report's peak, doubled in single precision"
grep -q 'given to bmb_report (twice its double-precision figure)' "$dom" || fail "page 2: sdot's note does not say its peak was doubled"
grep -q 'peak, 1 core: 16.0 GFLOP/s' "$dom" || fail "page 2: no peak line on dgemm's chart from bmb_report's peak"
echo "ok   rendered: --trans, --uplo and a batch named, packed, complex and single routines, bmb_report's peak doubled in single"

rm -rf "$T"
echo "all checks passed"
