<?php
// Basado en codigo.php original (V Ciclo - Compiladores)
$numeroEntero = 10;
$numeroFloat = 5.5;
$cadena = "El resultado es: ";

if ($numeroEntero > 10) {
    echo $cadena . "mayor que 10";
} elseif ($numeroEntero < 10) {
    echo $cadena . "menor que 10";
} else {
    echo $cadena . "igual a 10";
}

$suma = 0;
for ($i = 1; $i <= 5; $i++) {
    $suma += $i;
    echo "Iteracion " . $i . "\n";
}

echo "La suma del 1 al 5 es: " . $suma . "\n";

$contador = 5;
while ($contador >= 0) {
    echo "Contador: " . $contador . "\n";
    $contador--;
}

$numeroFloat *= 2;
echo "El numero flotante multiplicado por 2 es: " . $numeroFloat . "\n";
?>
