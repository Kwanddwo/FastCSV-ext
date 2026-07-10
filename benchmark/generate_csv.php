<?php
$path = $argv[1] ?? '/data.csv';
$n = (int)($argv[2] ?? 100000);

$h = fopen($path, 'w');
fputcsv($h, ['id', 'first_name', 'last_name', 'email', 'age', 'city', 'score']);
for ($i = 1; $i <= $n; $i++) {
    fputcsv($h, [
        $i,
        'FirstName' . $i,
        'LastName' . $i,
        'user' . $i . '@example.com',
        18 + ($i % 63),
        'City' . ($i % 50),
        1.0 + ($i % 100) / 10.0,
    ]);
}
fclose($h);
echo "Generated $path with $n records\n";
