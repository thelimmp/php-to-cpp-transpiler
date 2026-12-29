<?php
// Basado en test.php original (V Ciclo - Compiladores)
$var2 = 5.4;
$var = 0;
$var3 = 0;
$i = 0;

if ($var2 == 4) {
    $var = 4;

    if ($var2 == 4) {
        $var = 4;
    } else {
        if ($var2 == 4) {
            $var = 4;
        } else {
            $var3 = 4;
            $i = 528;
        }
    }
} elseif (5 == 6) {
    $i = 10;
} else {
    echo "Rama else ejecutada";
}

echo "Hola mundo";
echo ($i);
echo "var=" . $var . ", var3=" . $var3;
?>
