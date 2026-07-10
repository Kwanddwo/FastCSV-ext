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

echo "================================================================"
echo "  FastCSV Performance Benchmark"
echo "  Comparing: C library | PHP+FastCSV | PHP+SplFileObject"
echo "  5 iterations per impl, min time reported"
echo "  Separate temp files per impl"
echo "  Warm-up pass before timed reads"
echo "  CPU% = (user+sys CPU time / wall time) * 100"
echo "  RSS (KB) = peak VmHWM delta via /proc/self/status"
echo "================================================================"
echo ""

fmt_num() {
    local v="$1"
    if [ "$v" = "N/A" ]; then printf "%s" "N/A"; else printf "%.1f" "$v"; fi
}

for n in $RECORD_COUNTS; do
    echo "--- Records: $n ---"

    C_PATH="/tmp/fastcsv_bench_C_${n}.csv"
    FC_PATH="/tmp/fastcsv_bench_FastCSV_${n}.csv"
    SPL_PATH="/tmp/fastcsv_bench_SplFileObject_${n}.csv"

    declare -A write_t read_t write_cpu read_cpu rss_kb

    parse_output() {
        while IFS=: read -r impl op val; do
            case "$op" in
                write)           write_t["$impl"]=$val ;;
                read)            read_t["$impl"]=$val ;;
                write_cpu_pct)   write_cpu["$impl"]=$val ;;
                read_cpu_pct)    read_cpu["$impl"]=$val ;;
                rss_kb)          rss_kb["$impl"]=$val ;;
            esac
        done
    }

    parse_output < <("$C_BENCH" "$C_PATH" "$n")
    parse_output < <(php "$PHP_BENCH" "$FC_PATH" "$SPL_PATH" "$n")

    printf "\n%-20s │ %12s │ %12s │ %12s │ %10s │ %10s │ %7s │ %7s │ %9s\n" \
        "Implementation" "Write (s)" "Read (s)" "Total (s)" "vs C W" "vs C R" "W CPU%" "R CPU%" "RSS (KB)"
    printf "─────────────────────┼──────────────┼──────────────┼──────────────┼────────────┼────────────┼────────┼────────┼───────────\n"

    c_w="${write_t["C"]:-N/A}"
    c_r="${read_t["C"]:-N/A}"

    ratio() {
        local a="$1" b="$2"
        if [ "$a" = "N/A" ] || [ "$b" = "N/A" ]; then echo "N/A"; return; fi
        printf "%.2fx" "$(echo "scale=4; $a / $b" | bc -l 2>/dev/null)"
    }

    row() {
        local name="$1" w="$2" r="$3" wc="$4" rc="$5" rs="$6"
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
        local wc_disp rc_disp rs_disp
        wc_disp=$(fmt_num "$wc")
        rc_disp=$(fmt_num "$rc")
        rs_disp=$(printf "%.0f" "$rs" 2>/dev/null || echo "N/A")

        if [ "$total" != "N/A" ]; then
            printf "%-20s │ %12.6f │ %12.6f │ %12.6f │ %10s │ %10s │ %7s │ %7s │ %9s\n" \
                "$name" "$w" "$r" "$total" "$cw_ratio" "$cr_ratio" "$wc_disp" "$rc_disp" "$rs_disp"
        else
            printf "%-20s │ %12s │ %12s │ %12s │ %10s │ %10s │ %7s │ %7s │ %9s\n" \
                "$name" "$w" "$r" "$total" "$cw_ratio" "$cr_ratio" "$wc_disp" "$rc_disp" "$rs_disp"
        fi
    }

    row "C library" \
        "${write_t["C"]:-N/A}" "${read_t["C"]:-N/A}" \
        "${write_cpu["C"]:-N/A}" "${read_cpu["C"]:-N/A}" \
        "${rss_kb["C"]:-N/A}"

    row "PHP + FastCSV" \
        "${write_t["FastCSV"]:-N/A}" "${read_t["FastCSV"]:-N/A}" \
        "${write_cpu["FastCSV"]:-N/A}" "${read_cpu["FastCSV"]:-N/A}" \
        "${rss_kb["FastCSV"]:-N/A}"

    row "PHP + SplFileObject" \
        "${write_t["SplFileObject"]:-N/A}" "${read_t["SplFileObject"]:-N/A}" \
        "${write_cpu["SplFileObject"]:-N/A}" "${read_cpu["SplFileObject"]:-N/A}" \
        "${rss_kb["SplFileObject"]:-N/A}"

    echo ""
done
