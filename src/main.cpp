#include "ast.hpp"
#include "codegen.hpp"
#include "interpreter.hpp"
#include "lexer.hpp"
#include "optimizer.hpp"
#include "parser.hpp"
#include "semantic.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace {

void printUsage(const char* prog) {
    std::cout
        << "php2cpp - Transpilador e interprete PHP -> C++17 (5 fases)\n\n"
        << "Uso:\n"
        << "  " << prog << " <archivo.php> [opciones]\n\n"
        << "Opciones:\n"
        << "  -o <salida.cpp>   Guarda el codigo C++17 generado en un archivo\n"
        << "  --run             Ejecuta el programa directamente con el interprete AST\n"
        << "  --tokens          Muestra los tokens del analizador lexico\n"
        << "  --ast             Muestra el arbol sintactico abstracto (AST)\n"
        << "  --symbols         Muestra la tabla de simbolos y tipos inferidos\n"
        << "  --opt-stats       Muestra estadisticas del optimizador AST\n"
        << "  --no-opt          Desactiva el optimizador AST\n"
        << "  --no-using-std    Genera C++17 usando std:: explicito (sin using namespace std;)\n"
        << "  --strict-php      Modo estricto PHP (echo no agrega salto de linea automatico)\n"
        << "  --help            Muestra esta ayuda\n";
}

std::string readFile(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) {
        throw std::runtime_error("No se pudo abrir el archivo: " + path);
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc < 2) {
        printUsage(argv[0]);
        return 1;
    }

    std::string inputPath;
    std::string outputPath;
    bool runMode = false;
    bool showTokens = false;
    bool showAst = false;
    bool showSymbols = false;
    bool showOptStats = false;
    bool enableOpt = true;
    php2cpp::CodegenOptions cgOpts;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "-o") {
            if (i + 1 >= argc) {
                std::cerr << "Error: falta la ruta de salida despues de '-o'\n";
                return 1;
            }
            outputPath = argv[++i];
        } else if (arg == "--run") {
            runMode = true;
        } else if (arg == "--tokens") {
            showTokens = true;
        } else if (arg == "--ast") {
            showAst = true;
        } else if (arg == "--symbols") {
            showSymbols = true;
        } else if (arg == "--opt-stats") {
            showOptStats = true;
        } else if (arg == "--no-opt") {
            enableOpt = false;
        } else if (arg == "--no-using-std") {
            cgOpts.useNamespaceStd = false;
        } else if (arg == "--strict-php") {
            cgOpts.strictPhpEcho = true;
        } else if (!arg.empty() && arg[0] == '-') {
            std::cerr << "Error: opcion desconocida '" << arg << "'\n";
            return 1;
        } else {
            inputPath = arg;
        }
    }

    if (inputPath.empty()) {
        std::cerr << "Error: debe especificar un archivo PHP de entrada\n";
        return 1;
    }

    try {
        std::string source = readFile(inputPath);

        // Fase 1: Analisis lexico
        php2cpp::Lexer lexer(source);
        auto tokens = lexer.tokenize();
        if (showTokens) {
            std::cout << "=== TOKENS ===\n";
            for (const auto& t : tokens) {
                std::cout << "  [" << t.line << ":" << t.col << "] "
                          << php2cpp::tokenTypeName(t.type);
                if (!t.lexeme.empty()) std::cout << " -> '" << t.lexeme << "'";
                std::cout << "\n";
            }
            std::cout << "\n";
        }

        // Fase 2: Analisis sintactico
        php2cpp::Parser parser(std::move(tokens));
        php2cpp::Program program = parser.parse();

        // Fase 3: Analisis semantico + inferencia de tipos + hoisting PHP->C++
        php2cpp::SemanticAnalyzer semantic;
        semantic.analyze(program);
        if (showSymbols) {
            std::cout << "=== TABLA DE SIMBOLOS ===\n" << semantic.dumpSymbols() << "\n";
        }

        // Fase 4: Optimizacion AST
        php2cpp::OptStats stats;
        if (enableOpt) {
            php2cpp::Optimizer optimizer;
            stats = optimizer.optimize(program);
        }
        if (showAst) {
            std::cout << "=== AST ===\n" << php2cpp::dumpAst(program) << "\n";
        }
        if (showOptStats) {
            std::cerr << stats.summary() << "\n";
        }

        // Fase 5: Ejecucion o generacion de C++17
        if (runMode) {
            php2cpp::InterpreterOptions iOpts;
            iOpts.strictPhpEcho = cgOpts.strictPhpEcho;
            php2cpp::Interpreter interpreter(std::cout, iOpts);
            interpreter.execute(program);
            return 0;
        }

        php2cpp::CppCodegen codegen;
        std::string cppCode = codegen.generate(program, cgOpts);

        if (!outputPath.empty()) {
            std::ofstream out(outputPath);
            if (!out.is_open()) {
                std::cerr << "Error: no se pudo escribir en '" << outputPath << "'\n";
                return 1;
            }
            out << cppCode;
            std::cout << "Transpilacion exitosa -> " << outputPath << "\n";
            if (enableOpt) std::cout << stats.summary() << "\n";
        } else {
            std::cout << cppCode;
        }
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << "\n";
        return 1;
    }

    return 0;
}
