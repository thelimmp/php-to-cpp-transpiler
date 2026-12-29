<?php
function fibonacci(int $n): int {
    $a = 0;
    $b = 1;
    for ($i = 0; $i < $n; $i++) {
        $tmp = $a + $b;
        $a = $b;
        $b = $tmp;
    }
    return $a;
}

function hipotenusa(float $a, float $b): float {
    return sqrt(pow($a, 2) + pow($b, 2));
}

$titulo = "Demo PHP -> C++17";
echo $titulo . " (len=" . strlen($titulo) . ")" . PHP_EOL;

for ($k = 0; $k <= 8; $k++) {
    echo "fib(" . $k . ") = " . fibonacci($k) . PHP_EOL;
}

$h = hipotenusa(3.0, 4.0);
echo "Hipotenusa (3, 4) = " . $h . PHP_EOL;
echo "Minimo: " . min(12, 7) . ", Maximo: " . max(12, 7) . PHP_EOL;
?>
