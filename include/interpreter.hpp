#pragma once

#include "ast.hpp"

#include <ostream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace php2cpp {

class RuntimeError : public std::runtime_error {
public:
    int line;
    RuntimeError(const std::string& msg, int line_)
        : std::runtime_error("Error en ejecucion [" + std::to_string(line_) + "]: " + msg),
          line(line_) {}
};

struct InterpreterOptions {
    bool strictPhpEcho = false;
    long long maxSteps = 1000000;
};

class Interpreter {
public:
    using Value = std::variant<std::monostate, long long, double, std::string, bool>;

    explicit Interpreter(std::ostream& out, InterpreterOptions opts = {});
    void execute(const Program& program);

    static std::string formatValue(const Value& v);
    static bool isTruthy(const Value& v);
    static double toDouble(const Value& v, int line);

private:
    enum class Flow { None, Break, Continue, Return };

    struct Env {
        std::unordered_map<std::string, Value> vars;
    };

    std::ostream& out_;
    InterpreterOptions opts_;
    std::unordered_map<std::string, const FunctionDecl*> functions_;
    std::vector<Env> callStack_;
    Flow flow_ = Flow::None;
    Value returnVal_ = std::monostate{};
    long long steps_ = 0;

    void tick(int line);
    Env& currentEnv();
    void execStmt(const Stmt& stmt);
    void execBlock(const std::vector<StmtPtr>& stmts);
    Value evalExpr(const Expr& expr);
    Value callUserFunction(const FunctionDecl& fn, const std::vector<Value>& args, int line);
    Value callBuiltin(const std::string& name, const std::vector<Value>& args, int line);
    bool lastExprEndsWithNewline(const Expr& expr) const;
};

} // namespace php2cpp
