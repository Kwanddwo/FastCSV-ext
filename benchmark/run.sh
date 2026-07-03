#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
C_BENCH="$SCRIPT_DIR/bench_c"
PHP_BENCH="$SCRIPT_DIR/benchmark.php"
RECORD_COUNTS="${1:-1000 10000 100000}"

if [ ! -x "$C_BENCH" ]; then
    echo "Error: C benchmark not built. Run 'make' first." >&2
    exit 1
fi
if ! command -v php &>/dev/null; then
    echo "Error: php not found" >&2
    exit 1
fi

echo "=================================================="
echo "  FastCSV Performance Benchmark"
echo "  Comparing: C library | PHP+FastCSV | PHP+SplFileObject"
echo "  5 iterations per impl, min time reported"
echo "  Separate temp files per impl"
echo "  Warm-up pass before timed reads"
echo "=================================================="
echo ""

for n in $RECORD_COUNTS; do
    echo "--- Records: $n ---"

    C_PATH="/tmp/fastcsv_bench_C_${n}.csv"
    FC_PATH="/tmp/fastcsv_bench_FastCSV_${n}.csv"
    SPL_PATH="/tmp/fastcsv_bench_SplFileObject_${n}.csv"

    declare -A write_t read_t

    while IFS=: read -r impl op val; do
        if [ "$op" = "write" ]; then write_t["$impl"]=$val; fi
        if [ "$op" = "read" ];  then read_t["$impl"]=$val;  fi
    done < <("$C_BENCH" "$C_PATH" "$n")

    while IFS=: read -r impl op val; do
        if [ "$op" = "write" ]; then write_t["$impl"]=$val; fi
        if [ "$op" = "read" ];  then read_t["$impl"]=$val;  fi
    done < <(php "$PHP_BENCH" "$FC_PATH" "$SPL_PATH" "$n")

    printf "\n%-20s │ %12s │ %12s │ %12s │ %10s │ %10s\n" "Implementation" "Write (s)" "Read (s)" "Total (s)" "vs C W" "vs C R"
    printf "─────────────────────┼──────────────┼──────────────┼──────────────┼────────────┼────────────\n"

    c_w="${write_t["C"]:-N/A}"
    c_r="${read_t["C"]:-N/A}"
    f_w="${write_t["FastCSV"]:-N/A}"
    f_r="${read_t["FastCSV"]:-N/A}"
    s_w="${write_t["SplFileObject"]:-N/A}"
    s_r="${read_t["SplFileObject"]:-N/A}"

    ratio() {
        local a="$1" b="$2"
        if [ "$a" = "N/A" ] || [ "$b" = "N/A" ]; then echo "N/A"; return; fi
        printf "%.2fx" "$(echo "scale=4; $a / $b" | bc -l 2>/dev/null)"
    }

    row() {
        local name="$1" w="$2" r="$3"
        local cw_ratio cr_ratio
        if [ "$name" = "C library" ]; then
            cw_ratio="1.00x"
            cr_ratio="1.00x"
        else
            cw_ratio="$(ratio "$w" "$c_w")"
            cr_ratio="$(ratio "$r" "$c_r")"
        fi
        local total
        if [ "$w" != "N/A" ] && [ "$r" != "N/A" ]; then
            total=$(echo "scale=6; $w + $r" | bc -l 2>/dev/null)
        else
            total="N/A"
        fi
        if [ "$total" != "N/A" ]; then
            printf "%-20s │ %12.6f │ %12.6f │ %12.6f │ %10s │ %10s\n" "$name" "$w" "$r" "$total" "$cw_ratio" "$cr_ratio"
        else
            printf "%-20s │ %12s │ %12s │ %12s │ %10s │ %10s\n" "$name" "$w" "$r" "$total" "$cw_ratio" "$cr_ratio"
        fi
    }

    row "C library" "$c_w" "$c_r"
    row "PHP + FastCSV" "$f_w" "$f_r"
    row "PHP + SplFileObject" "$s_w" "$s_r"
    echo ""
done
