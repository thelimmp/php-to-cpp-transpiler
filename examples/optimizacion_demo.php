<?php
// Demostracion de optimizacion AST (constant folding, algebraica y codigo muerto)
$base = (2 + 3) * 4;
$etiqueta = "Valor" . " calculado: ";
$x = $base + 0;
$y = $x * 1;
$z = $y / 1;

if (5 == 6) {
    echo "Esta rama nunca se ejecutara (eliminada)";
} else {
    echo $etiqueta . $z;
}

while (false) {
    echo "Bucle muerto (eliminado)";
}

$cond = !(!($z > 10));
if ($cond) {
    echo "Mayor que 10 confirmado";
}
?>
