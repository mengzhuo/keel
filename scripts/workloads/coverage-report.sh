#!/usr/bin/env bash
# Copyright (c) 2026 Meng Zhuo
# SPDX-License-Identifier: BSD-3-Clause
#
# Merge the profraw files collected by the workload coverage lane and report
# which functions exported by libc.so the workloads exercised.
#
#   ./scripts/workloads/coverage-report.sh <work-dir> <profraw-dir>
#
# <work-dir> must contain libc-cov.so and is where the report files are
# written.  <profraw-dir> is the merged directory of the coverage-* artifacts.
#
# If scripts/workloads/coverage-allowlist.txt exists, every exported TEXT
# function that is still uncovered must be listed there; otherwise the run
# fails.  Without the allowlist the report is informational only.

set -euo pipefail

WORK=${1:?usage: coverage-report.sh <work-dir> <profraw-dir>}
COV=${2:?usage: coverage-report.sh <work-dir> <profraw-dir>}
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
ALLOWLIST=${COVERAGE_ALLOWLIST:-$ROOT/scripts/workloads/coverage-allowlist.txt}

WORK=$(CDPATH= cd -- "$WORK" && pwd)
COV=$(CDPATH= cd -- "$COV" && pwd)
LIBC=$WORK/libc-cov.so

[[ -f $LIBC ]] || { echo "error: $LIBC is missing" >&2; exit 1; }
command -v jq >/dev/null || { echo "error: jq is required" >&2; exit 1; }
command -v nm >/dev/null || { echo "error: nm is required" >&2; exit 1; }

HOST=$(rustc -vV | sed -n 's/^host: //p')
TOOLS="$(rustc --print sysroot)/lib/rustlib/$HOST/bin"
if [[ ! -x $TOOLS/llvm-profdata || ! -x $TOOLS/llvm-cov ]]; then
    TOOLS=$(dirname "$(command -v llvm-profdata)")
fi
[[ -x $TOOLS/llvm-profdata ]] || { echo "error: llvm-profdata not found" >&2; exit 1; }
[[ -x $TOOLS/llvm-cov ]] || { echo "error: llvm-cov not found" >&2; exit 1; }

shopt -s nullglob
profraw=("$COV"/*.profraw)
shopt -u nullglob
[[ ${#profraw[@]} -gt 0 ]] || {
    echo "error: no .profraw files under $COV" >&2
    exit 1
}

PROFDATA=$WORK/coverage.profdata
JSON=$WORK/coverage.json
REPORT=$WORK/coverage-report.txt

"$TOOLS/llvm-profdata" merge -sparse "${profraw[@]}" -o "$PROFDATA"
"$TOOLS/llvm-cov" export "$LIBC" -instr-profile="$PROFDATA" >"$JSON"
"$TOOLS/llvm-cov" report "$LIBC" -instr-profile="$PROFDATA" \
    --ignore-filename-regex='(^|/)(\.cargo|rustc)/' >"$REPORT"

# Functions with a non-zero entry count were actually called.
jq -r '.data[0].functions[] | select(.count > 0) | .name' "$JSON" |
    sort -u >"$WORK/covered-functions.txt"

# Only TEXT symbols are executable functions; data exports (stdin, optarg,
# ...) cannot have coverage.
nm -D --defined-only "$LIBC" |
    awk '$2 ~ /^[TtWw]$/ {print $3}' |
    sort -u >"$WORK/exported-functions.txt"

comm -23 "$WORK/exported-functions.txt" "$WORK/covered-functions.txt" \
    >"$WORK/uncovered-functions.txt"

TOTAL=$(wc -l <"$WORK/exported-functions.txt")
HIT=$(comm -12 "$WORK/exported-functions.txt" "$WORK/covered-functions.txt" | wc -l)
[[ $TOTAL -gt 0 ]] || { echo "error: no exported functions found" >&2; exit 1; }
PCT=$(awk -v hit="$HIT" -v total="$TOTAL" 'BEGIN { printf "%.1f", 100 * hit / total }')

echo "exported functions: $TOTAL"
echo "covered functions:  $HIT ($PCT%)"
echo "uncovered functions: $(wc -l <"$WORK/uncovered-functions.txt")"
awk '/^TOTAL/ { print "line coverage:      " $0 }' "$REPORT"

if [[ -f $ALLOWLIST ]]; then
    sort -u "$ALLOWLIST" >"$WORK/coverage-allowlist.sorted"
    comm -23 "$WORK/uncovered-functions.txt" "$WORK/coverage-allowlist.sorted" \
        >"$WORK/new-uncovered-functions.txt"
    if [[ -s $WORK/new-uncovered-functions.txt ]]; then
        echo "::error::newly uncovered exported functions:"
        sed 's/^/  /' "$WORK/new-uncovered-functions.txt"
        echo "Update the workloads, or add the names to $ALLOWLIST." >&2
        exit 1
    fi
    echo "allowlist:          $ALLOWLIST"
else
    echo "warning: $ALLOWLIST is missing; coverage is report-only" >&2
    echo "To gate future runs, review uncovered-functions.txt and commit it as" >&2
    echo "  sort -u $WORK/uncovered-functions.txt > $ALLOWLIST" >&2
fi
