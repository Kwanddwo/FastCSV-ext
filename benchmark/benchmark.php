<?php

$ITERATIONS = 5;

function get_peak_rss_kb(): int {
    $f = fopen("/proc/self/status", "r");
    $val = -1;
    while ($line = fgets($f)) {
        if (sscanf($line, "VmHWM: %ld kB", $val) === 1) break;
    }
    fclose($f);
    return $val;
}

function build_headers(int $n): array {
    $h = [];
    for ($i = 1; $i <= $n; $i++) {
        $h[] = $i === 1 ? 'id' : ($i === $n ? 'score' : "col$i");
    }
    return $h;
}

function generate_record(int $i, int $n): array {
    $rec = [];
    for ($j = 1; $j <= $n; $j++) {
        if ($j === 1) {
            $rec[] = $i;
        } elseif ($j === $n) {
            $rec[] = 1.0 + ($i % 100) / 10.0;
        } else {
            $rec[] = "val{$i}_$j";
        }
    }
    return $rec;
}

function benchmark(string $path, int $cols, int $rows): array {
    global $ITERATIONS;
    $headers = build_headers($cols);

    if (!extension_loaded('fastcsv')) {
        return ['write_ms' => 'N/A', 'read_ms' => 'N/A', 'write_cpu_pct' => 'N/A', 'read_cpu_pct' => 'N/A', 'rss_kb' => 'N/A'];
    }

    $rss_start = get_peak_rss_kb();

    // Write phase — $ITERATIONS iterations, min time
    $min_w = INF;
    $best_w_cpu = 0;
    for ($i = 0; $i < $ITERATIONS; $i++) {
        @unlink($path);
        $config = new FastCSVConfig();
        $config->setPath($path)->setDelimiter(',')->setEnclosure('"')->setHasHeader(true);
        $writer = new FastCSVWriter($config, $headers);

        $u1 = getrusage();
        $t1 = hrtime(true);
        for ($j = 1; $j <= $rows; $j++) {
            $writer->writeRecord(generate_record($j, $cols));
        }
        $writer->close();
        $t2 = hrtime(true);
        $u2 = getrusage();

        $wall = ($t2 - $t1) / 1e9;
        $cpu = ($u2['ru_utime.tv_sec'] - $u1['ru_utime.tv_sec'])
             + ($u2['ru_utime.tv_usec'] - $u1['ru_utime.tv_usec']) / 1e6
             + ($u2['ru_stime.tv_sec'] - $u1['ru_stime.tv_sec'])
             + ($u2['ru_stime.tv_usec'] - $u1['ru_stime.tv_usec']) / 1e6;
        $cpu_pct = $wall > 0 ? ($cpu / $wall) * 100 : 0;

        if ($wall < $min_w) {
            $min_w = $wall;
            $best_w_cpu = $cpu_pct;
        }
    }

    // Write a fresh file for read benchmarking
    @unlink($path);
    $write_config = new FastCSVConfig();
    $write_config->setPath($path)->setDelimiter(',')->setEnclosure('"')->setHasHeader(true);
    $write = new FastCSVWriter($write_config, $headers);
    for ($j = 1; $j <= $rows; $j++) {
        $write->writeRecord(generate_record($j, $cols));
    }
    $write->close();

    // Warm-up read pass
    $warmup_config = new FastCSVConfig();
    $warmup_config->setPath($path)->setHasHeader(true);
    $warmup = new FastCSVReader($warmup_config);
    $warmup->getHeaders();
    while ($warmup->nextRecord() !== null) {}
    $warmup->rewind();
    $warmup->getHeaders();
    $warmup->close();

    // Read phase — $ITERATIONS iterations, min time
    $min_r = INF;
    $best_r_cpu = 0;
    for ($i = 0; $i < $ITERATIONS; $i++) {
        $rc = new FastCSVConfig();
        $rc->setPath($path)->setHasHeader(true);
        $rd = new FastCSVReader($rc);
        $rd->getHeaders();

        $u1 = getrusage();
        $t1 = hrtime(true);
        while ($rd->nextRecord() !== null) {}
        $rd->close();
        $t2 = hrtime(true);
        $u2 = getrusage();

        $wall = ($t2 - $t1) / 1e9;
        $cpu = ($u2['ru_utime.tv_sec'] - $u1['ru_utime.tv_sec'])
             + ($u2['ru_utime.tv_usec'] - $u1['ru_utime.tv_usec']) / 1e6
             + ($u2['ru_stime.tv_sec'] - $u1['ru_stime.tv_sec'])
             + ($u2['ru_stime.tv_usec'] - $u1['ru_stime.tv_usec']) / 1e6;
        $cpu_pct = $wall > 0 ? ($cpu / $wall) * 100 : 0;

        if ($wall < $min_r) {
            $min_r = $wall;
            $best_r_cpu = $cpu_pct;
        }
    }

    @unlink($path);
    $rss_end = get_peak_rss_kb();
    $rss = ($rss_start >= 0 && $rss_end >= 0) ? $rss_end - $rss_start : 0;

    return [
        'write_ms' => $min_w,
        'read_ms' => $min_r,
        'write_cpu_pct' => $best_w_cpu,
        'read_cpu_pct' => $best_r_cpu,
        'rss_kb' => $rss,
    ];
}

if ($argc < 4) {
    fwrite(STDERR, "Usage: php {$argv[0]} <temp_path> <columns> <rows>\n");
    exit(1);
}

$path = $argv[1];
$cols = (int)$argv[2];
$rows = (int)$argv[3];

$result = benchmark($path, $cols, $rows);

echo "FastCSV:write_ms:{$result['write_ms']}\n";
echo "FastCSV:write_cpu_pct:{$result['write_cpu_pct']}\n";
echo "FastCSV:read_ms:{$result['read_ms']}\n";
echo "FastCSV:read_cpu_pct:{$result['read_cpu_pct']}\n";
echo "FastCSV:rss_kb:{$result['rss_kb']}\n";
