<?php

$ITERATIONS = 5;
$headers = ['id', 'first_name', 'last_name', 'email', 'age', 'city', 'score'];

function generateRecord(int $i): array {
    return [
        $i,
        'FirstName' . $i,
        'LastName' . $i,
        'user' . $i . '@example.com',
        18 + ($i % 63),
        'City' . ($i % 50),
        1.0 + ($i % 100) / 10.0,
    ];
}

function benchFastCSV(string $path, int $n): array {
    $headers = $GLOBALS['headers'];

    $config = new FastCSVConfig();
    $config->setPath($path)->setDelimiter(',')->setEnclosure('"')->setHasHeader(true);
    $writer = new FastCSVWriter($config, $headers);

    $t1 = hrtime(true);
    for ($i = 1; $i <= $n; $i++) {
        $writer->writeRecord(generateRecord($i));
    }
    $writer->close();
    $t2 = hrtime(true);
    $writeTime = ($t2 - $t1) / 1e9;

    $readConfig = new FastCSVConfig();
    $readConfig->setPath($path)->setHasHeader(true);
    $reader = new FastCSVReader($readConfig);
    $reader->getHeaders();

    while ($reader->nextRecord() !== null) {}

    $reader->rewind();
    $reader->getHeaders();

    $t1 = hrtime(true);
    while ($reader->nextRecord() !== null) {}
    $reader->close();
    $t2 = hrtime(true);
    $readTime = ($t2 - $t1) / 1e9;

    return [$writeTime, $readTime];
}

function benchSplFileObject(string $path, int $n): array {
    $headers = $GLOBALS['headers'];

    $t1 = hrtime(true);
    $fh = fopen($path, 'w');
    fputcsv($fh, $headers, ',', '"', '');
    for ($i = 1; $i <= $n; $i++) {
        fputcsv($fh, generateRecord($i), ',', '"', '');
    }
    fclose($fh);
    $t2 = hrtime(true);
    $writeTime = ($t2 - $t1) / 1e9;

    $file = new SplFileObject($path, 'r');
    $file->setFlags(SplFileObject::READ_CSV | SplFileObject::READ_AHEAD | SplFileObject::SKIP_EMPTY);
    $file->fgetcsv();

    while (!$file->eof()) {
        $row = $file->fgetcsv();
        if ($row === false) break;
    }

    $file->rewind();
    $file->fgetcsv();

    $t1 = hrtime(true);
    while (!$file->eof()) {
        $row = $file->fgetcsv();
        if ($row === false) break;
    }
    $file = null;
    $t2 = hrtime(true);
    $readTime = ($t2 - $t1) / 1e9;

    return [$writeTime, $readTime];
}

if ($argc < 3) {
    fwrite(STDERR, "Usage: php {$argv[0]} <fastcsv_path> <spl_path> <num_records>\n");
    exit(1);
}

$fastcsvPath = $argv[1];
$splPath = $argv[2];
$numRecords = isset($argv[3]) ? (int)$argv[3] : 1000;

if (extension_loaded('fastcsv')) {
    $minW = INF; $minR = INF;
    for ($i = 0; $i < $ITERATIONS; $i++) {
        @unlink($fastcsvPath);
        [$w, $r] = benchFastCSV($fastcsvPath, $numRecords);
        if ($w < $minW) $minW = $w;
        if ($r < $minR) $minR = $r;
    }
    @unlink($fastcsvPath);
    echo "FastCSV:write:{$minW}\n";
    echo "FastCSV:read:{$minR}\n";
} else {
    echo "FastCSV:write:N/A\n";
    echo "FastCSV:read:N/A\n";
}

$minW = INF; $minR = INF;
for ($i = 0; $i < $ITERATIONS; $i++) {
    @unlink($splPath);
    [$w, $r] = benchSplFileObject($splPath, $numRecords);
    if ($w < $minW) $minW = $w;
    if ($r < $minR) $minR = $r;
}
@unlink($splPath);
echo "SplFileObject:write:{$minW}\n";
echo "SplFileObject:read:{$minR}\n";
