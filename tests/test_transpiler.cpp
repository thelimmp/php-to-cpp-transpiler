#include "codegen.hpp"
#include "interpreter.hpp"
#include "lexer.hpp"
#include "optimizer.hpp"
#include "parser.hpp"
#include "semantic.hpp"

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>

namespace {

int gPassed = 0;
int gFailed = 0;

void check(bool cond, const std::string& name) {
    if (cond) {
        gPassed++;
        std::cout << "[PASS] " << name << "\n";
    } else {
        gFailed++;
        std::cerr << "[FAIL] " << name << "\n";
    }
}

template <typename Err>
bool throwsError(const std::string& phpCode) {
    try {
        php2cpp::Lexer lex(phpCode);
        auto tokens = lex.tokenize();
        php2cpp::Parser parser(std::move(tokens));
        auto prog = parser.parse();
        php2cpp::SemanticAnalyzer sem;
        sem.analyze(prog);
        return false;
    } catch (const Err&) {
        return true;
    } catch (...) {
        return false;
    }
}

std::string runPhp(const std::string& phpCode, bool optimize = true, bool strictPhp = false) {
    php2cpp::Lexer lex(phpCode);
    auto tokens = lex.tokenize();
    php2cpp::Parser parser(std::move(tokens));
    auto prog = parser.parse();
    php2cpp::SemanticAnalyzer sem;
    sem.analyze(prog);
    if (optimize) {
        php2cpp::Optimizer opt;
        opt.optimize(prog);
    }
    std::ostringstream oss;
    php2cpp::Interpreter interp(oss, {strictPhp, 100000});
    interp.execute(prog);
    return oss.str();
}

std::string transpilePhp(const std::string& phpCode,
                         php2cpp::CodegenOptions opts = {},
                         bool optimize = true,
                         php2cpp::OptStats* outStats = nullptr) {
    php2cpp::Lexer lex(phpCode);
    auto tokens = lex.tokenize();
    php2cpp::Parser parser(std::move(tokens));
    auto prog = parser.parse();
    php2cpp::SemanticAnalyzer sem;
    sem.analyze(prog);
    if (optimize) {
        php2cpp::Optimizer opt;
        auto st = opt.optimize(prog);
        if (outStats) *outStats = st;
    }
    php2cpp::CppCodegen cg;
    return cg.generate(prog, opts);
}

} // namespace

int main() {
    // --- Lexer tests ---
    {
        php2cpp::Lexer lex("<?php $a = 5.4; /* comentario */ echo $a . \"\\n\"; ?>");
        auto toks = lex.tokenize();
        check(toks.size() == 12, "Lexer tokenizes PHP tags, float, comment, concat, string");
        check(toks[1].type == php2cpp::TokenType::Variable && toks[1].lexeme == "a",
              "Lexer strips '$' into Variable lexeme");
    }
    check(throwsError<php2cpp::LexerError>("<?php $123 = 5; ?>"),
          "Lexer rejects variable starting with digit ($123)");
    check(throwsError<php2cpp::LexerError>("<?php $a = \"sin cerrar; ?>"),
          "Lexer rejects unterminated double-quoted string");
    check(throwsError<php2cpp::LexerError>("<?php /* comentario sin cerrar"),
          "Lexer rejects unterminated block comment");
    {
        php2cpp::Lexer lex("<?php $x = 'hola\\n'; $y = .5; # hash comment\n ?>");
        auto toks = lex.tokenize();
        check(toks[3].type == php2cpp::TokenType::StringLiteral && toks[3].lexeme == "hola\\n",
              "Lexer preserves literal \\n in single-quoted PHP string");
        check(toks[7].type == php2cpp::TokenType::FloatLiteral && toks[7].lexeme == ".5",
              "Lexer parses leading-dot float (.5)");
    }

    // --- Parser & AST tests ---
    {
        php2cpp::Lexer lex("<?php $x = 1; if ($x == 1) { echo $x; } elseif ($x == 2) { echo 2; } else { echo 3; } ?>");
        php2cpp::Parser p(lex.tokenize());
        auto prog = p.parse();
        php2cpp::SemanticAnalyzer sem;
        sem.analyze(prog);
        std::string ast = php2cpp::dumpAst(prog);
        check(ast.find("If") != std::string::npos && ast.find("Else:") != std::string::npos,
              "Parser builds chained if/elseif/else AST");
    }
    check(throwsError<php2cpp::ParseError>("<?php $a = 1 echo $a; ?>"),
          "Parser rejects missing semicolon");
    check(throwsError<php2cpp::ParseError>("<?php $a = (1 + 2; ?>"),
          "Parser rejects unclosed parenthesis");
    {
        std::string code = "<?php function suma(int $a, int $b): int { return $a + $b; } echo suma(3, 4); ?>";
        check(runPhp(code) == "7\n", "Parser + Interpreter handle typed PHP functions");
    }
    {
        std::string code = "<?php $i = 0; do { echo $i; $i++; } while ($i < 3); ?>";
        check(runPhp(code) == "0\n1\n2\n", "Parser + Interpreter handle do-while loop");
    }

    // --- Semantic tests ---
    check(throwsError<php2cpp::SemanticError>("<?php echo $noExiste; ?>"),
          "Semantic rejects undeclared variable");
    check(throwsError<php2cpp::SemanticError>("<?php break; ?>"),
          "Semantic rejects break outside loop");
    check(throwsError<php2cpp::SemanticError>("<?php continue; ?>"),
          "Semantic rejects continue outside loop");
    check(throwsError<php2cpp::SemanticError>("<?php return 5; ?>"),
          "Semantic rejects return outside function");
    check(throwsError<php2cpp::SemanticError>("<?php $x = 10 / 0; ?>"),
          "Semantic rejects division by zero literal");
    check(throwsError<php2cpp::SemanticError>("<?php $x = 10; $x = \"texto\"; ?>"),
          "Semantic rejects assigning string to int variable");
    check(throwsError<php2cpp::SemanticError>("<?php $x = \"abc\"; $x++; ?>"),
          "Semantic rejects ++ on string variable");
    check(throwsError<php2cpp::SemanticError>("<?php echo foo(1); ?>"),
          "Semantic rejects call to undeclared function");

    // --- PHP-to-C++ Scope Hoisting test ---
    {
        std::string code = "<?php $c = 1; if ($c == 1) { $res = 42; } else { $res = 99; } echo $res; ?>";
        std::string cpp = transpilePhp(code);
        check(cpp.find("int res = 0;") != std::string::npos,
              "Semantic hoists variable first assigned inside if-branch");
        check(runPhp(code) == "42\n", "Interpreter executes hoisted variable correctly");
    }

    // --- Optimizer tests ---
    {
        php2cpp::OptStats st;
        std::string code = "<?php $a = (2 + 3) * 4; $b = $a + 0; $c = $b * 1; if (5 == 6) { echo 0; } while (false) { echo 1; } echo $c; ?>";
        std::string cpp = transpilePhp(code, {}, true, &st);
        check(st.constantsFolded >= 3, "Optimizer folds constant arithmetic and comparisons");
        check(st.algebraicSimplifications >= 2, "Optimizer applies algebraic simplifications (+0, *1)");
        check(st.deadBranchesEliminated == 1, "Optimizer eliminates dead if(false) branch");
        check(st.deadLoopsEliminated == 1, "Optimizer eliminates dead while(false) loop");
        check(cpp.find("int a = 20;") != std::string::npos, "Optimized C++ emits folded constant 20");
    }

    // --- Codegen options tests ---
    {
        std::string code = "<?php $s = \"hola\"; echo $s; ?>";
        std::string cppStd = transpilePhp(code, {true, false});
        std::string cppNoStd = transpilePhp(code, {false, false});
        check(cppStd.find("using namespace std;") != std::string::npos &&
                  cppStd.find("cout << s << endl;") != std::string::npos,
              "Codegen emits 'using namespace std;' by default");
        check(cppNoStd.find("using namespace std;") == std::string::npos &&
                  cppNoStd.find("std::cout << s << std::endl;") != std::string::npos,
              "Codegen supports --no-using-std with explicit std::");
    }
    {
        std::string code = "<?php echo \"A\"; echo \"B\"; ?>";
        check(runPhp(code, true, false) == "A\nB\n", "Default echo adds newline when missing");
        check(runPhp(code, true, true) == "AB", "Strict PHP echo omits automatic newline");
    }
    {
        std::string code = "<?php $s = \"Hola\"; $s .= \" \"; $s .= 123; echo $s; ?>";
        std::string cpp = transpilePhp(code);
        check(cpp.find("php_str(123)") != std::string::npos,
              "Codegen emits php_str helper for '.=' with numeric RHS");
        check(runPhp(code) == "Hola 123\n", "Interpreter handles '.=' concatenation with int");
    }

    // --- Control flow & operators ---
    {
        std::string code = "<?php $sum = 0; for ($i = 1; $i <= 5; $i++) { if ($i == 3) { continue; } $sum += $i; } echo $sum; ?>";
        check(runPhp(code) == "12\n", "for + continue + += computes expected sum (12)");
    }

    std::cout << "\nResumen: " << gPassed << " pasaron, " << gFailed << " fallaron.\n";
    return gFailed == 0 ? 0 : 1;
}
