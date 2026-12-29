# php-to-cpp-transpiler (`php2cpp`)

A modular **5-phase PHP → C++17 transpiler, AST optimizer, and direct interpreter** written in modern C++17 (`-Wall -Wextra -Werror`).

Originally developed as a regex/line-by-line PHP-to-C++ translator for the *Compilers* course (5th Semester, Systems Engineering — UNA Puno), and completely redesigned with a real compiler architecture: lexer, recursive-descent parser, semantic analyzer with type inference & scope hoisting, AST optimizer, C++17 code generator, and tree-walking interpreter.

---

## Architecture (5 Phases)

1. **Lexer (`src/lexer.cpp`)** — Tokenizes PHP tags (`<?php`, `?>`), comments (`//`, `#`, `/* ... */`), variables (`$var`), single/double-quoted strings with escapes, integers/floats (including `.5`), compound/strict operators (`===`, `!==`, `+=`, `.=`, `++`, `--`), and `PHP_EOL`. Reports lexical errors with `line:col`.
2. **Parser (`src/parser.cpp`)** — Recursive-descent parser building a typed AST (`include/ast.hpp`) with proper operator precedence, supporting `echo`, `if / elseif / else`, `while`, `do-while`, `for`, `break`, `continue`, `function` (with optional PHP type hints and return types), and `return`.
3. **Semantic Analyzer (`src/semantic.cpp`)** — Infers concrete C++ types (`int`, `double`, `string`, `bool`) for PHP `$` variables, validates operators/arity/control-flow, detects literal division by zero, and performs **PHP-to-C++ scope hoisting** (variables first assigned inside `if`/loop blocks and read outside are hoisted to the enclosing C++ scope automatically).
4. **AST Optimizer (`src/optimizer.cpp`)** — Performs constant folding (arithmetic, comparisons, string concatenation `.`, logical ops), algebraic simplifications (`+0`, `-0`, `*1`, `/1`, `*0`, `!(!x)`), dead branch elimination (`if (true/false)`), and dead loop elimination (`while (false)` / `for (...; false; ...)`).
5. **Code Generator & Interpreter (`src/codegen.cpp`, `src/interpreter.cpp`)** — Emits clean, readable C++17 (with `using namespace std;` by default, or explicit `std::` via `--no-using-std`) including only the headers and `inline php_str` helper actually needed so generated code compiles with **zero warnings** under `-Wall -Wextra -Werror`. Also includes `--run` to execute the AST directly with identical output.

---

## Build

Requires `g++` with C++17 support (no external dependencies).

```bash
# Transpiler CLI
g++ -std=c++17 -Wall -Wextra -Werror -O2 -Iinclude \
  src/lexer.cpp src/ast.cpp src/parser.cpp src/semantic.cpp \
  src/optimizer.cpp src/interpreter.cpp src/codegen.cpp src/main.cpp \
  -o php2cpp

# Unit test suite
g++ -std=c++17 -Wall -Wextra -Werror -O2 -Iinclude \
  src/lexer.cpp src/ast.cpp src/parser.cpp src/semantic.cpp \
  src/optimizer.cpp src/interpreter.cpp src/codegen.cpp tests/test_transpiler.cpp \
  -o test_transpiler
```

---

## Usage

```bash
# Transpile PHP to stdout (with using namespace std;)
./php2cpp examples/condicionales_test.php

# Transpile to a C++17 file and compile + run
./php2cpp examples/bucles_y_operadores.php -o salida.cpp
g++ -std=c++17 -Wall -Wextra -Werror -O2 salida.cpp -o salida
./salida

# Run directly via AST interpreter
./php2cpp examples/funciones_y_fibonacci.php --run

# Inspect compiler phases
./php2cpp examples/optimizacion_demo.php --tokens --symbols --ast --opt-stats

# Emit explicit std:: (without using namespace std;)
./php2cpp examples/condicionales_test.php --no-using-std

# Disable automatic newline on echo (strict PHP behavior)
./php2cpp examples/condicionales_test.php --strict-php --run
```

---

## Examples

| File | Highlights |
| --- | --- |
| `examples/condicionales_test.php` | Upgraded version of the original `test.php`: decimals, nested `if/elseif/else`, `echo` |
| `examples/bucles_y_operadores.php` | Upgraded version of the original `codigo.php`: `for`, `while`, `+=`, `*=`, `--`, `.` concat |
| `examples/funciones_y_fibonacci.php` | Typed PHP functions, `PHP_EOL`, built-ins (`sqrt`, `pow`, `strlen`, `min`, `max`) |
| `examples/optimizacion_demo.php` | Constant folding, algebraic simplification, dead branch/loop elimination |

---

## Tests & CI

```bash
./test_transpiler
```

GitHub Actions (`.github/workflows/ci.yml`) compiles `php2cpp` and `test_transpiler` with `-std=c++17 -Wall -Wextra -Werror -O2`, runs all unit tests, transpiles every example in `examples/*.php`, compiles each generated `.cpp` with `-Werror`, and verifies byte-for-byte stdout equivalence with `--run`.

---

## License

MIT License — see [LICENSE](LICENSE).
