#include "optimizer.hpp"

#include <cmath>
#include <iomanip>
#include <sstream>

namespace php2cpp {
namespace {

std::string litToString(const LiteralExpr& lit) {
    if (lit.valueType == ValueType::String) return std::get<std::string>(lit.value);
    if (lit.valueType == ValueType::Int) return std::to_string(std::get<long long>(lit.value));
    if (lit.valueType == ValueType::Double) {
        std::ostringstream oss;
        oss << std::setprecision(10) << std::defaultfloat << std::get<double>(lit.value);
        return oss.str();
    }
    if (lit.valueType == ValueType::Bool) return std::get<bool>(lit.value) ? "1" : "";
    return "";
}

bool exprToBool(const LiteralExpr& lit) {
    if (lit.valueType == ValueType::Bool) return std::get<bool>(lit.value);
    if (lit.valueType == ValueType::Int) return std::get<long long>(lit.value) != 0;
    if (lit.valueType == ValueType::Double) return std::get<double>(lit.value) != 0.0;
    if (lit.valueType == ValueType::String) {
        const auto& s = std::get<std::string>(lit.value);
        return !s.empty() && s != "0";
    }
    return false;
}

} // namespace

std::string OptStats::summary() const {
    std::ostringstream out;
    out << "Optimizacion AST: "
        << constantsFolded << " constante(s) plegada(s), "
        << algebraicSimplifications << " simplificacion(es) algebraica(s), "
        << deadBranchesEliminated << " rama(s) muerta(s) eliminada(s), "
        << deadLoopsEliminated << " bucle(s) muerto(s) eliminado(s) "
        << "(total: " << total() << ")";
    return out.str();
}

OptStats Optimizer::optimize(Program& program) {
    stats_ = {};
    for (auto& fn : program.functions) {
        optimizeBlock(fn.body);
    }
    optimizeBlock(program.statements);
    return stats_;
}

bool Optimizer::isLiteralBool(const Expr& e, bool& out) const {
    if (auto* lit = dynamic_cast<const LiteralExpr*>(&e)) {
        if (lit->valueType == ValueType::Bool) {
            out = std::get<bool>(lit->value);
            return true;
        }
    }
    return false;
}

bool Optimizer::isLiteralInt(const Expr& e, long long& out) const {
    if (auto* lit = dynamic_cast<const LiteralExpr*>(&e)) {
        if (lit->valueType == ValueType::Int) {
            out = std::get<long long>(lit->value);
            return true;
        }
    }
    return false;
}

bool Optimizer::isLiteralDouble(const Expr& e, double& out) const {
    if (auto* lit = dynamic_cast<const LiteralExpr*>(&e)) {
        if (lit->valueType == ValueType::Double) {
            out = std::get<double>(lit->value);
            return true;
        }
    }
    return false;
}

bool Optimizer::isLiteralNumber(const Expr& e, double& out) const {
    long long iv = 0;
    if (isLiteralInt(e, iv)) {
        out = static_cast<double>(iv);
        return true;
    }
    return isLiteralDouble(e, out);
}

bool Optimizer::isZero(const Expr& e) const {
    double v = 0.0;
    return isLiteralNumber(e, v) && v == 0.0;
}

bool Optimizer::isOne(const Expr& e) const {
    double v = 0.0;
    return isLiteralNumber(e, v) && v == 1.0;
}

void Optimizer::optimizeBlock(std::vector<StmtPtr>& stmts) {
    std::vector<StmtPtr> out;
    out.reserve(stmts.size());
    for (auto& s : stmts) {
        auto opt = optimizeStmt(std::move(s));
        if (!opt) continue;
        // Flatten empty blocks created by eliminated branches
        if (auto* blk = dynamic_cast<BlockStmt*>(opt.get())) {
            if (blk->statements.empty()) continue;
        }
        out.push_back(std::move(opt));
    }
    stmts = std::move(out);
}

StmtPtr Optimizer::optimizeStmt(StmtPtr stmt) {
    if (!stmt) return nullptr;

    if (auto* es = dynamic_cast<ExprStmt*>(stmt.get())) {
        es->expr = optimizeExpr(std::move(es->expr));
        return stmt;
    }
    if (auto* ec = dynamic_cast<EchoStmt*>(stmt.get())) {
        for (auto& a : ec->args) {
            a = optimizeExpr(std::move(a));
        }
        return stmt;
    }
    if (auto* blk = dynamic_cast<BlockStmt*>(stmt.get())) {
        optimizeBlock(blk->statements);
        return stmt;
    }
    if (auto* ifs = dynamic_cast<IfStmt*>(stmt.get())) {
        ifs->cond = optimizeExpr(std::move(ifs->cond));
        ifs->thenBranch = optimizeStmt(std::move(ifs->thenBranch));
        if (ifs->elseBranch) {
            ifs->elseBranch = optimizeStmt(std::move(ifs->elseBranch));
        }
        bool condVal = false;
        if (isLiteralBool(*ifs->cond, condVal)) {
            stats_.deadBranchesEliminated++;
            if (condVal) {
                return std::move(ifs->thenBranch);
            }
            if (ifs->elseBranch) {
                return std::move(ifs->elseBranch);
            }
            return std::make_unique<BlockStmt>(std::vector<StmtPtr>{}, ifs->line, ifs->col);
        }
        return stmt;
    }
    if (auto* ws = dynamic_cast<WhileStmt*>(stmt.get())) {
        ws->cond = optimizeExpr(std::move(ws->cond));
        bool condVal = false;
        if (isLiteralBool(*ws->cond, condVal) && !condVal) {
            stats_.deadLoopsEliminated++;
            return std::make_unique<BlockStmt>(std::vector<StmtPtr>{}, ws->line, ws->col);
        }
        ws->body = optimizeStmt(std::move(ws->body));
        return stmt;
    }
    if (auto* dws = dynamic_cast<DoWhileStmt*>(stmt.get())) {
        dws->body = optimizeStmt(std::move(dws->body));
        dws->cond = optimizeExpr(std::move(dws->cond));
        return stmt;
    }
    if (auto* fs = dynamic_cast<ForStmt*>(stmt.get())) {
        if (fs->init) fs->init = optimizeExpr(std::move(fs->init));
        if (fs->cond) fs->cond = optimizeExpr(std::move(fs->cond));
        if (fs->update) fs->update = optimizeExpr(std::move(fs->update));
        bool condVal = false;
        if (fs->cond && isLiteralBool(*fs->cond, condVal) && !condVal) {
            stats_.deadLoopsEliminated++;
            return std::make_unique<BlockStmt>(std::vector<StmtPtr>{}, fs->line, fs->col);
        }
        fs->body = optimizeStmt(std::move(fs->body));
        return stmt;
    }
    if (auto* rs = dynamic_cast<ReturnStmt*>(stmt.get())) {
        if (rs->value) rs->value = optimizeExpr(std::move(rs->value));
        return stmt;
    }
    return stmt;
}

ExprPtr Optimizer::optimizeExpr(ExprPtr expr) {
    if (!expr) return nullptr;

    if (auto* un = dynamic_cast<UnaryExpr*>(expr.get())) {
        un->operand = optimizeExpr(std::move(un->operand));
        if (auto* lit = dynamic_cast<LiteralExpr*>(un->operand.get())) {
            if (un->op == "-" && lit->valueType == ValueType::Int) {
                stats_.constantsFolded++;
                return std::make_unique<LiteralExpr>(ValueType::Int, -std::get<long long>(lit->value),
                                                     un->line, un->col);
            }
            if (un->op == "-" && lit->valueType == ValueType::Double) {
                stats_.constantsFolded++;
                return std::make_unique<LiteralExpr>(ValueType::Double, -std::get<double>(lit->value),
                                                     un->line, un->col);
            }
            if (un->op == "+" && (lit->valueType == ValueType::Int || lit->valueType == ValueType::Double)) {
                stats_.algebraicSimplifications++;
                return std::move(un->operand);
            }
            if (un->op == "!") {
                stats_.constantsFolded++;
                return std::make_unique<LiteralExpr>(ValueType::Bool, !exprToBool(*lit),
                                                     un->line, un->col);
            }
        }
        // Double negation: !(!x) -> x (when x is already bool)
        if (un->op == "!") {
            if (auto* inner = dynamic_cast<UnaryExpr*>(un->operand.get())) {
                if (inner->op == "!" && inner->operand->inferredType == ValueType::Bool) {
                    stats_.algebraicSimplifications++;
                    return std::move(inner->operand);
                }
            }
        }
        return expr;
    }

    if (auto* asg = dynamic_cast<AssignExpr*>(expr.get())) {
        asg->value = optimizeExpr(std::move(asg->value));
        return expr;
    }

    if (auto* call = dynamic_cast<CallExpr*>(expr.get())) {
        for (auto& a : call->args) a = optimizeExpr(std::move(a));
        return expr;
    }

    if (auto* bin = dynamic_cast<BinaryExpr*>(expr.get())) {
        bin->left = optimizeExpr(std::move(bin->left));
        bin->right = optimizeExpr(std::move(bin->right));

        auto* llit = dynamic_cast<LiteralExpr*>(bin->left.get());
        auto* rlit = dynamic_cast<LiteralExpr*>(bin->right.get());

        // Constant folding when both sides are literals
        if (llit && rlit) {
            const std::string& op = bin->op;
            if (op == "." && !llit->isPhpEol && !rlit->isPhpEol) {
                stats_.constantsFolded++;
                return std::make_unique<LiteralExpr>(
                    ValueType::String, litToString(*llit) + litToString(*rlit), bin->line, bin->col);
            }
            if (op == "&&") {
                stats_.constantsFolded++;
                return std::make_unique<LiteralExpr>(
                    ValueType::Bool, exprToBool(*llit) && exprToBool(*rlit), bin->line, bin->col);
            }
            if (op == "||") {
                stats_.constantsFolded++;
                return std::make_unique<LiteralExpr>(
                    ValueType::Bool, exprToBool(*llit) || exprToBool(*rlit), bin->line, bin->col);
            }
            if (llit->valueType == ValueType::Int && rlit->valueType == ValueType::Int) {
                long long a = std::get<long long>(llit->value);
                long long b = std::get<long long>(rlit->value);
                if (op == "+") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Int, a + b, bin->line, bin->col); }
                if (op == "-") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Int, a - b, bin->line, bin->col); }
                if (op == "*") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Int, a * b, bin->line, bin->col); }
                if (op == "/" && b != 0) {
                    stats_.constantsFolded++;
                    return std::make_unique<LiteralExpr>(ValueType::Int, a / b, bin->line, bin->col);
                }
                if (op == "%" && b != 0) {
                    stats_.constantsFolded++;
                    return std::make_unique<LiteralExpr>(ValueType::Int, a % b, bin->line, bin->col);
                }
                if (op == "==" || op == "===") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Bool, a == b, bin->line, bin->col); }
                if (op == "!=" || op == "!==") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Bool, a != b, bin->line, bin->col); }
                if (op == "<") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Bool, a < b, bin->line, bin->col); }
                if (op == "<=") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Bool, a <= b, bin->line, bin->col); }
                if (op == ">") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Bool, a > b, bin->line, bin->col); }
                if (op == ">=") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Bool, a >= b, bin->line, bin->col); }
            }
            double da = 0.0, db = 0.0;
            if (isLiteralNumber(*llit, da) && isLiteralNumber(*rlit, db)) {
                if (op == "+") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Double, da + db, bin->line, bin->col); }
                if (op == "-") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Double, da - db, bin->line, bin->col); }
                if (op == "*") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Double, da * db, bin->line, bin->col); }
                if (op == "/" && db != 0.0) { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Double, da / db, bin->line, bin->col); }
                if (op == "==") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Bool, da == db, bin->line, bin->col); }
                if (op == "!=") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Bool, da != db, bin->line, bin->col); }
                if (op == "<") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Bool, da < db, bin->line, bin->col); }
                if (op == "<=") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Bool, da <= db, bin->line, bin->col); }
                if (op == ">") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Bool, da > db, bin->line, bin->col); }
                if (op == ">=") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Bool, da >= db, bin->line, bin->col); }
            }
            if (llit->valueType == ValueType::Bool && rlit->valueType == ValueType::Bool) {
                bool a = std::get<bool>(llit->value);
                bool b = std::get<bool>(rlit->value);
                if (op == "==" || op == "===") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Bool, a == b, bin->line, bin->col); }
                if (op == "!=" || op == "!==") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Bool, a != b, bin->line, bin->col); }
            }
            if (llit->valueType == ValueType::String && rlit->valueType == ValueType::String) {
                const auto& a = std::get<std::string>(llit->value);
                const auto& b = std::get<std::string>(rlit->value);
                if (op == "==" || op == "===") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Bool, a == b, bin->line, bin->col); }
                if (op == "!=" || op == "!==") { stats_.constantsFolded++; return std::make_unique<LiteralExpr>(ValueType::Bool, a != b, bin->line, bin->col); }
            }
        }

        // Algebraic simplifications
        const std::string& op = bin->op;
        if (op == "+" && isZero(*bin->right)) {
            stats_.algebraicSimplifications++;
            return std::move(bin->left);
        }
        if (op == "+" && isZero(*bin->left)) {
            stats_.algebraicSimplifications++;
            return std::move(bin->right);
        }
        if (op == "-" && isZero(*bin->right)) {
            stats_.algebraicSimplifications++;
            return std::move(bin->left);
        }
        if (op == "*" && isOne(*bin->right)) {
            stats_.algebraicSimplifications++;
            return std::move(bin->left);
        }
        if (op == "*" && isOne(*bin->left)) {
            stats_.algebraicSimplifications++;
            return std::move(bin->right);
        }
        if (op == "*" && (isZero(*bin->left) || isZero(*bin->right))) {
            if (bin->left->inferredType == ValueType::Int && bin->right->inferredType == ValueType::Int) {
                stats_.algebraicSimplifications++;
                return std::make_unique<LiteralExpr>(ValueType::Int, 0LL, bin->line, bin->col);
            }
        }
        if (op == "/" && isOne(*bin->right)) {
            stats_.algebraicSimplifications++;
            return std::move(bin->left);
        }
        return expr;
    }

    return expr;
}

} // namespace php2cpp
