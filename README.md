# Transpilador PHP → C++17 (`php2cpp`)

[![CI](https://github.com/thelimmp/php-to-cpp-transpiler/actions/workflows/ci.yml/badge.svg)](https://github.com/thelimmp/php-to-cpp-transpiler/actions/workflows/ci.yml)
![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?style=flat-square&logo=cplusplus&logoColor=white)
![PHP](https://img.shields.io/badge/Origen-PHP-777BB4?style=flat-square&logo=php&logoColor=white)
![Licencia: MIT](https://img.shields.io/badge/Licencia-MIT-10B981?style=flat-square)

Transpilador modular de **5 fases de PHP a C++17**, optimizador de **AST** e intérprete directo escrito en **C++17 moderno** (compilado con `-Wall -Wextra -Werror`, sin dependencias externas). Convierte código PHP con inferencia de tipos y *scope hoisting* automático a C++17 limpio y ejecutable.

## Características principales

- **Lexer completo (`src/lexer.cpp`):** tags `<?php`/`?>`, comentarios (`//`, `#`, `/* */`), variables `$var`, cadenas simples/dobles con escapes, enteros/decimales (incluyendo `.5`), operadores compuestos/estrictos (`===`, `!==`, `+=`, `.=`, `++`, `--`) y `PHP_EOL`, con errores `línea:col`.
- **Parser descendente recursivo (`src/parser.cpp`):** AST tipado con precedencia completa para `echo`, `if / elseif / else`, `while`, `do-while`, `for`, `break`, `continue`, `function` (con *type hints* opcionales) y `return`.
- **Analizador semántico con *scope hoisting* (`src/semantic.cpp`):** infiere tipos concretos (`int`, `double`, `string`, `bool`), detecta división literal por cero y eleva automáticamente al ámbito superior en C++ las variables definidas dentro de `if`/bucles y leídas afuera.
- **Optimizador AST (`src/optimizer.cpp`):** *constant folding*, simplificación algebraica (`+0`, `-0`, `*1`, `/1`, `*0`, `!(!x)`), eliminación de ramas muertas y bucles muertos.
- **Codegen C++17 + Intérprete (`src/codegen.cpp`, `src/interpreter.cpp`):** emite C++17 listo para compilar sin warnings (con `using namespace std;` por defecto o `std::` explícito con `--no-using-std`) e incluye `--run` para ejecución directa.

## Arquitectura (Pipeline de 5 fases)

```text
Código PHP (.php)
   │
   ▼
1. Lexer               → Tokens con línea:columna
   │
   ▼
2. Parser (RD)         → AST tipado (include/ast.hpp)
   │
   ▼
3. Analizador Semántico→ Inferencia de tipos + scope hoisting PHP → C++
   │
   ▼
4. Optimizador AST     → Constant folding, simplificación y dead code elim.
   │
   ├─► 5a. Codegen C++ → Código C++17 nativo compilable con g++ -Werror
   └─► 5b. Intérprete  → Ejecución directa del AST (--run)
```

## Ejemplos incluidos

| Archivo | Contenido destacado |
| :--- | :--- |
| `examples/condicionales_test.php` | Decimales, `if / elseif / else` anidados y `echo` |
| `examples/bucles_y_operadores.php` | `for`, `while`, `+=`, `*=`, `--` y concatenación `.` |
| `examples/funciones_y_fibonacci.php` | Funciones tipadas, `PHP_EOL` y funciones nativas (`sqrt`, `pow`, `strlen`, `min`, `max`) |
| `examples/optimizacion_demo.php` | *Constant folding*, simplificación algebraica y eliminación de código muerto |

## Inicio rápido

```bash
git clone https://github.com/thelimmp/php-to-cpp-transpiler.git
cd php-to-cpp-transpiler

g++ -std=c++17 -Wall -Wextra -Werror -O2 -Iinclude \
  src/lexer.cpp src/ast.cpp src/parser.cpp src/semantic.cpp \
  src/optimizer.cpp src/interpreter.cpp src/codegen.cpp src/main.cpp \
  -o php2cpp

# Transpilar a stdout (con using namespace std;)
./php2cpp examples/condicionales_test.php

# Transpilar, compilar y ejecutar en C++17
./php2cpp examples/bucles_y_operadores.php -o salida.cpp
g++ -std=c++17 -Wall -Wextra -Werror -O2 salida.cpp -o salida && ./salida

# Ejecutar directo con el intérprete AST o inspeccionar fases
./php2cpp examples/funciones_y_fibonacci.php --run
./php2cpp examples/optimizacion_demo.php --tokens --symbols --ast --opt-stats
./php2cpp examples/condicionales_test.php --no-using-std
./php2cpp examples/condicionales_test.php --strict-php --run
```

## Pruebas y CI

```bash
g++ -std=c++17 -Wall -Wextra -Werror -O2 -Iinclude \
  src/lexer.cpp src/ast.cpp src/parser.cpp src/semantic.cpp \
  src/optimizer.cpp src/interpreter.cpp src/codegen.cpp tests/test_transpiler.cpp \
  -o test_transpiler
./test_transpiler
```

GitHub Actions (`.github/workflows/ci.yml`) compila con `-Werror`, ejecuta las **34 pruebas unitarias**, transpila cada archivo de `examples/*.php`, compila el C++17 generado y verifica equivalencia exacta *byte a byte* frente a `--run`.

## Estructura del proyecto

```text
php-to-cpp-transpiler/
├── .github/workflows/ci.yml   # Compilación -Werror, tests y equivalencia stdout
├── include/                   # Headers de cada fase
├── src/                       # Implementaciones C++17 y CLI
├── tests/test_transpiler.cpp  # 34 pruebas unitarias
├── examples/                  # 4 programas PHP de demostración
├── LICENSE
└── README.md
```

## Autor y Licencia

Desarrollado por **Andersson C.** ([@thelimmp](https://github.com/thelimmp)).  
Distribuido bajo la licencia [MIT](LICENSE).
