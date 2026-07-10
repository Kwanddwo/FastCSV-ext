#!/bin/bash
set -euo pipefail

DIR="$(cd "$(dirname "$0")" && pwd)"
LABEL="${FASTCSV_LABEL:-FastCSV}"

ARCH=$(uname -m)

echo "==============================================================="
echo "  FastCSV PHP Extension - Docker Benchmark (CPU & Memory)"
echo "==============================================================="
echo "  $ARCH"
echo ""

fmt_ms() {
    if [ "$1" = "N/A" ]; then printf "%10s" "N/A"; else printf "%10.3fms" "$(echo "scale=3; $1 * 1000" | bc -l)"; fi
}
fmt_cpu() {
    if [ "$1" = "N/A" ]; then printf "%6s" "N/A"; else printf "%5.1f%%" "$1"; fi
}
fmt_rss() {
    if [ "$1" = "N/A" ] || [ "$1" = "0" ]; then printf "%7s" "N/A"; else printf "%7s KB" "$1"; fi
}

for spec in "3 10000" "30 10000"; do
    read -r cols rows <<< "$spec"
    TMP_CSV="/tmp/fc_bench_${cols}col.csv"

    output=$(php "$DIR/benchmark.php" "$TMP_CSV" "$cols" "$rows")

    write_ms=N/A; read_ms=N/A; w_cpu=N/A; r_cpu=N/A; rss=N/A
    while IFS=: read -r impl key val; do
        case "$key" in
            write_ms)     write_ms=$val ;;
            read_ms)      read_ms=$val ;;
            write_cpu_pct) w_cpu=$val ;;
            read_cpu_pct)  r_cpu=$val ;;
            rss_kb)       rss=$val ;;
        esac
    done <<< "$output"

    echo "File: ${cols} columns, ${rows} rows"
    echo "-----------------------------------------------------------------"
    printf "  %-24s %10s %10s %8s %8s\n" \
        "Configuration" "Write (ms)" "Read (ms)" "CPU %" "RSS (KB)"
    printf "  %-24s %10s %10s %8s %8s\n" \
        "---" "---" "---" "---" "---"
    printf "  %-24s %10s %10s %8s %8s\n" \
        "$LABEL" "$(fmt_ms "$write_ms")" "$(fmt_ms "$read_ms")" \
        "$(fmt_cpu "$w_cpu")" "$(fmt_rss "$rss")"
    echo ""
done
