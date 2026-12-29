#include "interpreter.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace php2cpp {

Interpreter::Interpreter(std::ostream& out, InterpreterOptions opts)
    : out_(out), opts_(opts) {}

std::string Interpreter::formatValue(const Value& v) {
    if (std::holds_alternative<long long>(v)) {
        return std::to_string(std::get<long long>(v));
    }
    if (std::holds_alternative<double>(v)) {
        std::ostringstream oss;
        oss << std::setprecision(6) << std::defaultfloat << std::get<double>(v);
        return oss.str();
    }
    if (std::holds_alternative<std::string>(v)) {
        return std::get<std::string>(v);
    }
    if (std::holds_alternative<bool>(v)) {
        return std::get<bool>(v) ? "1" : "";
    }
    return "";
}

bool Interpreter::isTruthy(const Value& v) {
    if (std::holds_alternative<bool>(v)) return std::get<bool>(v);
    if (std::holds_alternative<long long>(v)) return std::get<long long>(v) != 0;
    if (std::holds_alternative<double>(v)) return std::get<double>(v) != 0.0;
    if (std::holds_alternative<std::string>(v)) {
        const auto& s = std::get<std::string>(v);
        return !s.empty() && s != "0";
    }
    return false;
}

double Interpreter::toDouble(const Value& v, int line) {
    if (std::holds_alternative<long long>(v)) return static_cast<double>(std::get<long long>(v));
    if (std::holds_alternative<double>(v)) return std::get<double>(v);
    if (std::holds_alternative<bool>(v)) return std::get<bool>(v) ? 1.0 : 0.0;
    throw RuntimeError("Se esperaba un valor numerico", line);
}

void Interpreter::tick(int line) {
    if (++steps_ > opts_.maxSteps) {
        throw RuntimeError("Limite de ejecucion excedido (posible bucle infinito)", line);
    }
}

Interpreter::Env& Interpreter::currentEnv() {
    return callStack_.back();
}

bool Interpreter::lastExprEndsWithNewline(const Expr& expr) const {
    if (auto* bin = dynamic_cast<const BinaryExpr*>(&expr)) {
        if (bin->op == ".") return lastExprEndsWithNewline(*bin->right);
    }
    if (auto* lit = dynamic_cast<const LiteralExpr*>(&expr)) {
        if (lit->isPhpEol) return true;
        if (lit->valueType == ValueType::String) {
            const auto& s = std::get<std::string>(lit->value);
            return !s.empty() && s.back() == '\n';
        }
    }
    return false;
}

void Interpreter::execute(const Program& program) {
    functions_.clear();
    callStack_.clear();
    flow_ = Flow::None;
    returnVal_ = std::monostate{};
    steps_ = 0;

    for (const auto& fn : program.functions) {
        functions_[fn.name] = &fn;
    }

    callStack_.emplace_back();
    for (const auto& s : program.statements) {
        execStmt(*s);
        if (flow_ != Flow::None) break;
    }
    callStack_.pop_back();
}

void Interpreter::execBlock(const std::vector<StmtPtr>& stmts) {
    for (const auto& s : stmts) {
        execStmt(*s);
        if (flow_ != Flow::None) return;
    }
}

void Interpreter::execStmt(const Stmt& stmt) {
    tick(stmt.line);
    if (flow_ != Flow::None) return;

    if (auto* es = dynamic_cast<const ExprStmt*>(&stmt)) {
        evalExpr(*es->expr);
    } else if (auto* ec = dynamic_cast<const EchoStmt*>(&stmt)) {
        for (const auto& a : ec->args) {
            out_ << formatValue(evalExpr(*a));
        }
        if (!opts_.strictPhpEcho && !ec->args.empty() && !lastExprEndsWithNewline(*ec->args.back())) {
            out_ << '\n';
        }
    } else if (auto* blk = dynamic_cast<const BlockStmt*>(&stmt)) {
        execBlock(blk->statements);
    } else if (auto* ifs = dynamic_cast<const IfStmt*>(&stmt)) {
        if (isTruthy(evalExpr(*ifs->cond))) {
            execStmt(*ifs->thenBranch);
        } else if (ifs->elseBranch) {
            execStmt(*ifs->elseBranch);
        }
    } else if (auto* ws = dynamic_cast<const WhileStmt*>(&stmt)) {
        while (isTruthy(evalExpr(*ws->cond))) {
            tick(ws->line);
            execStmt(*ws->body);
            if (flow_ == Flow::Break) {
                flow_ = Flow::None;
                break;
            }
            if (flow_ == Flow::Continue) {
                flow_ = Flow::None;
                continue;
            }
            if (flow_ == Flow::Return) return;
        }
    } else if (auto* dws = dynamic_cast<const DoWhileStmt*>(&stmt)) {
        do {
            tick(dws->line);
            execStmt(*dws->body);
            if (flow_ == Flow::Break) {
                flow_ = Flow::None;
                break;
            }
            if (flow_ == Flow::Continue) {
                flow_ = Flow::None;
            }
            if (flow_ == Flow::Return) return;
        } while (isTruthy(evalExpr(*dws->cond)));
    } else if (auto* fs = dynamic_cast<const ForStmt*>(&stmt)) {
        if (fs->init) evalExpr(*fs->init);
        while (!fs->cond || isTruthy(evalExpr(*fs->cond))) {
            tick(fs->line);
            execStmt(*fs->body);
            if (flow_ == Flow::Break) {
                flow_ = Flow::None;
                break;
            }
            if (flow_ == Flow::Continue) {
                flow_ = Flow::None;
            }
            if (flow_ == Flow::Return) return;
            if (fs->update) evalExpr(*fs->update);
        }
    } else if (dynamic_cast<const BreakStmt*>(&stmt)) {
        flow_ = Flow::Break;
    } else if (dynamic_cast<const ContinueStmt*>(&stmt)) {
        flow_ = Flow::Continue;
    } else if (auto* rs = dynamic_cast<const ReturnStmt*>(&stmt)) {
        returnVal_ = rs->value ? evalExpr(*rs->value) : Value(std::monostate{});
        flow_ = Flow::Return;
    }
}

Interpreter::Value Interpreter::evalExpr(const Expr& expr) {
    if (auto* lit = dynamic_cast<const LiteralExpr*>(&expr)) {
        if (lit->valueType == ValueType::Int) return std::get<long long>(lit->value);
        if (lit->valueType == ValueType::Double) return std::get<double>(lit->value);
        if (lit->valueType == ValueType::String) return std::get<std::string>(lit->value);
        if (lit->valueType == ValueType::Bool) return std::get<bool>(lit->value);
    }

    if (auto* v = dynamic_cast<const VarExpr*>(&expr)) {
        auto it = currentEnv().vars.find(v->name);
        if (it == currentEnv().vars.end()) {
            throw RuntimeError("Variable '$" + v->name + "' no definida", v->line);
        }
        return it->second;
    }

    if (auto* un = dynamic_cast<const UnaryExpr*>(&expr)) {
        Value val = evalExpr(*un->operand);
        if (un->op == "!") return !isTruthy(val);
        if (std::holds_alternative<double>(val)) {
            double d = std::get<double>(val);
            return un->op == "-" ? -d : d;
        }
        long long n = std::holds_alternative<long long>(val) ? std::get<long long>(val) : static_cast<long long>(toDouble(val, un->line));
        return un->op == "-" ? -n : n;
    }

    if (auto* up = dynamic_cast<const UpdateExpr*>(&expr)) {
        auto it = currentEnv().vars.find(up->name);
        if (it == currentEnv().vars.end()) {
            throw RuntimeError("Variable '$" + up->name + "' no definida", up->line);
        }
        long long delta = (up->op == "++") ? 1 : -1;
        Value oldVal = it->second;
        if (std::holds_alternative<double>(oldVal)) {
            Value newVal = std::get<double>(oldVal) + static_cast<double>(delta);
            it->second = newVal;
            return up->isPrefix ? newVal : oldVal;
        }
        long long newVal = std::get<long long>(oldVal) + delta;
        it->second = newVal;
        return up->isPrefix ? Value(newVal) : oldVal;
    }

    if (auto* bin = dynamic_cast<const BinaryExpr*>(&expr)) {
        if (bin->op == "&&") {
            return isTruthy(evalExpr(*bin->left)) && isTruthy(evalExpr(*bin->right));
        }
        if (bin->op == "||") {
            return isTruthy(evalExpr(*bin->left)) || isTruthy(evalExpr(*bin->right));
        }
        Value l = evalExpr(*bin->left);
        Value r = evalExpr(*bin->right);
        if (bin->op == ".") {
            return formatValue(l) + formatValue(r);
        }
        if (bin->op == "==" || bin->op == "===") {
            if (std::holds_alternative<std::string>(l) && std::holds_alternative<std::string>(r)) {
                return std::get<std::string>(l) == std::get<std::string>(r);
            }
            if (std::holds_alternative<bool>(l) && std::holds_alternative<bool>(r)) {
                return std::get<bool>(l) == std::get<bool>(r);
            }
            return toDouble(l, bin->line) == toDouble(r, bin->line);
        }
        if (bin->op == "!=" || bin->op == "!==") {
            if (std::holds_alternative<std::string>(l) && std::holds_alternative<std::string>(r)) {
                return std::get<std::string>(l) != std::get<std::string>(r);
            }
            if (std::holds_alternative<bool>(l) && std::holds_alternative<bool>(r)) {
                return std::get<bool>(l) != std::get<bool>(r);
            }
            return toDouble(l, bin->line) != toDouble(r, bin->line);
        }

        bool isDouble = std::holds_alternative<double>(l) || std::holds_alternative<double>(r);
        double dl = toDouble(l, bin->line);
        double dr = toDouble(r, bin->line);

        if (bin->op == "<") return dl < dr;
        if (bin->op == "<=") return dl <= dr;
        if (bin->op == ">") return dl > dr;
        if (bin->op == ">=") return dl >= dr;
        if (bin->op == "%") {
            long long ir = static_cast<long long>(dr);
            if (ir == 0) throw RuntimeError("Modulo por cero", bin->line);
            return static_cast<long long>(dl) % ir;
        }
        if (bin->op == "/") {
            if (dr == 0.0) throw RuntimeError("Division por cero", bin->line);
            if (!isDouble) return static_cast<long long>(dl) / static_cast<long long>(dr);
            return dl / dr;
        }
        if (isDouble) {
            if (bin->op == "+") return dl + dr;
            if (bin->op == "-") return dl - dr;
            if (bin->op == "*") return dl * dr;
        } else {
            long long il = std::get<long long>(l);
            long long ir = std::get<long long>(r);
            if (bin->op == "+") return il + ir;
            if (bin->op == "-") return il - ir;
            if (bin->op == "*") return il * ir;
        }
    }

    if (auto* asg = dynamic_cast<const AssignExpr*>(&expr)) {
        Value rhs = evalExpr(*asg->value);
        if (asg->op == "=") {
            currentEnv().vars[asg->name] = rhs;
            return rhs;
        }
        auto it = currentEnv().vars.find(asg->name);
        if (it == currentEnv().vars.end()) {
            throw RuntimeError("Variable '$" + asg->name + "' no definida", asg->line);
        }
        if (asg->op == ".=") {
            it->second = formatValue(it->second) + formatValue(rhs);
            return it->second;
        }
        bool isDouble = std::holds_alternative<double>(it->second) || std::holds_alternative<double>(rhs);
        double dl = toDouble(it->second, asg->line);
        double dr = toDouble(rhs, asg->line);
        if (asg->op == "+=") {
            it->second = isDouble ? Value(dl + dr) : Value(static_cast<long long>(dl) + static_cast<long long>(dr));
        } else if (asg->op == "-=") {
            it->second = isDouble ? Value(dl - dr) : Value(static_cast<long long>(dl) - static_cast<long long>(dr));
        } else if (asg->op == "*=") {
            it->second = isDouble ? Value(dl * dr) : Value(static_cast<long long>(dl) * static_cast<long long>(dr));
        } else if (asg->op == "/=") {
            if (dr == 0.0) throw RuntimeError("Division por cero", asg->line);
            it->second = isDouble ? Value(dl / dr) : Value(static_cast<long long>(dl) / static_cast<long long>(dr));
        } else if (asg->op == "%=") {
            long long ir = static_cast<long long>(dr);
            if (ir == 0) throw RuntimeError("Modulo por cero", asg->line);
            it->second = Value(static_cast<long long>(dl) % ir);
        }
        return it->second;
    }

    if (auto* call = dynamic_cast<const CallExpr*>(&expr)) {
        std::vector<Value> args;
        args.reserve(call->args.size());
        for (const auto& a : call->args) {
            args.push_back(evalExpr(*a));
        }
        auto it = functions_.find(call->name);
        if (it != functions_.end()) {
            return callUserFunction(*it->second, args, call->line);
        }
        return callBuiltin(call->name, args, call->line);
    }

    return std::monostate{};
}

Interpreter::Value Interpreter::callUserFunction(const FunctionDecl& fn, const std::vector<Value>& args, int /*line*/) {
    Env frame;
    for (size_t i = 0; i < fn.params.size(); ++i) {
        frame.vars[fn.params[i].name] = args[i];
    }
    callStack_.push_back(std::move(frame));
    Flow prevFlow = flow_;
    flow_ = Flow::None;
    returnVal_ = std::monostate{};
    execBlock(fn.body);
    Value result = returnVal_;
    returnVal_ = std::monostate{};
    flow_ = prevFlow;
    callStack_.pop_back();
    return result;
}

Interpreter::Value Interpreter::callBuiltin(const std::string& name, const std::vector<Value>& args, int line) {
    if (name == "abs") {
        if (std::holds_alternative<long long>(args[0])) return std::llabs(std::get<long long>(args[0]));
        return std::fabs(toDouble(args[0], line));
    }
    if (name == "sqrt") return std::sqrt(toDouble(args[0], line));
    if (name == "pow") return std::pow(toDouble(args[0], line), toDouble(args[1], line));
    if (name == "strlen") return static_cast<long long>(formatValue(args[0]).size());
    if (name == "min") {
        if (std::holds_alternative<long long>(args[0]) && std::holds_alternative<long long>(args[1])) {
            return std::min(std::get<long long>(args[0]), std::get<long long>(args[1]));
        }
        return std::min(toDouble(args[0], line), toDouble(args[1], line));
    }
    if (name == "max") {
        if (std::holds_alternative<long long>(args[0]) && std::holds_alternative<long long>(args[1])) {
            return std::max(std::get<long long>(args[0]), std::get<long long>(args[1]));
        }
        return std::max(toDouble(args[0], line), toDouble(args[1], line));
    }
    throw RuntimeError("Funcion no soportada: '" + name + "'", line);
}

} // namespace php2cpp
