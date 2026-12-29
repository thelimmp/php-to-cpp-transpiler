#include "ast.hpp"

#include <sstream>

namespace php2cpp {

std::string valueTypeName(ValueType t) {
    switch (t) {
        case ValueType::Unknown: return "unknown";
        case ValueType::Int: return "int";
        case ValueType::Double: return "double";
        case ValueType::String: return "string";
        case ValueType::Bool: return "bool";
        case ValueType::Void: return "void";
        case ValueType::Auto: return "auto";
    }
    return "unknown";
}

std::string cppTypeName(ValueType t, bool useNamespaceStd) {
    switch (t) {
        case ValueType::Int: return "int";
        case ValueType::Double: return "double";
        case ValueType::String: return useNamespaceStd ? "string" : "std::string";
        case ValueType::Bool: return "bool";
        case ValueType::Void: return "void";
        case ValueType::Auto:
        case ValueType::Unknown: return "auto";
    }
    return "auto";
}

namespace {

void pad(std::ostringstream& out, int indent) {
    for (int i = 0; i < indent; ++i) out << "  ";
}

void dumpExpr(const Expr& expr, std::ostringstream& out, int indent) {
    pad(out, indent);
    if (auto* lit = dynamic_cast<const LiteralExpr*>(&expr)) {
        out << "Literal(" << valueTypeName(lit->valueType) << ": ";
        if (lit->isPhpEol) {
            out << "PHP_EOL";
        } else if (lit->valueType == ValueType::Int) {
            out << std::get<long long>(lit->value);
        } else if (lit->valueType == ValueType::Double) {
            out << std::get<double>(lit->value);
        } else if (lit->valueType == ValueType::String) {
            out << "\"" << std::get<std::string>(lit->value) << "\"";
        } else if (lit->valueType == ValueType::Bool) {
            out << (std::get<bool>(lit->value) ? "true" : "false");
        }
        out << ")\n";
    } else if (auto* v = dynamic_cast<const VarExpr*>(&expr)) {
        out << "Var($" << v->name << " : " << valueTypeName(v->inferredType) << ")\n";
    } else if (auto* u = dynamic_cast<const UnaryExpr*>(&expr)) {
        out << "Unary(" << u->op << ")\n";
        dumpExpr(*u->operand, out, indent + 1);
    } else if (auto* up = dynamic_cast<const UpdateExpr*>(&expr)) {
        out << "Update(" << (up->isPrefix ? up->op + "$" + up->name : "$" + up->name + up->op) << ")\n";
    } else if (auto* b = dynamic_cast<const BinaryExpr*>(&expr)) {
        out << "Binary(" << b->op << " : " << valueTypeName(b->inferredType) << ")\n";
        dumpExpr(*b->left, out, indent + 1);
        dumpExpr(*b->right, out, indent + 1);
    } else if (auto* a = dynamic_cast<const AssignExpr*>(&expr)) {
        out << "Assign($" << a->name << " " << a->op;
        if (a->isDeclaration) out << " [decl:" << valueTypeName(a->declaredType) << "]";
        if (a->isHoisted) out << " [hoisted]";
        out << ")\n";
        dumpExpr(*a->value, out, indent + 1);
    } else if (auto* c = dynamic_cast<const CallExpr*>(&expr)) {
        out << "Call(" << c->name << " : " << valueTypeName(c->inferredType) << ")\n";
        for (const auto& arg : c->args) dumpExpr(*arg, out, indent + 1);
    }
}

void dumpStmt(const Stmt& stmt, std::ostringstream& out, int indent) {
    pad(out, indent);
    if (auto* es = dynamic_cast<const ExprStmt*>(&stmt)) {
        out << "ExprStmt\n";
        dumpExpr(*es->expr, out, indent + 1);
    } else if (auto* ec = dynamic_cast<const EchoStmt*>(&stmt)) {
        out << "Echo\n";
        for (const auto& a : ec->args) dumpExpr(*a, out, indent + 1);
    } else if (auto* blk = dynamic_cast<const BlockStmt*>(&stmt)) {
        out << "Block\n";
        for (const auto& s : blk->statements) dumpStmt(*s, out, indent + 1);
    } else if (auto* ifs = dynamic_cast<const IfStmt*>(&stmt)) {
        out << "If\n";
        pad(out, indent + 1);
        out << "Cond:\n";
        dumpExpr(*ifs->cond, out, indent + 2);
        pad(out, indent + 1);
        out << "Then:\n";
        dumpStmt(*ifs->thenBranch, out, indent + 2);
        if (ifs->elseBranch) {
            pad(out, indent + 1);
            out << "Else:\n";
            dumpStmt(*ifs->elseBranch, out, indent + 2);
        }
    } else if (auto* ws = dynamic_cast<const WhileStmt*>(&stmt)) {
        out << "While\n";
        dumpExpr(*ws->cond, out, indent + 1);
        dumpStmt(*ws->body, out, indent + 1);
    } else if (auto* dws = dynamic_cast<const DoWhileStmt*>(&stmt)) {
        out << "DoWhile\n";
        dumpStmt(*dws->body, out, indent + 1);
        dumpExpr(*dws->cond, out, indent + 1);
    } else if (auto* fs = dynamic_cast<const ForStmt*>(&stmt)) {
        out << "For\n";
        if (fs->init) {
            pad(out, indent + 1);
            out << "Init:\n";
            dumpExpr(*fs->init, out, indent + 2);
        }
        if (fs->cond) {
            pad(out, indent + 1);
            out << "Cond:\n";
            dumpExpr(*fs->cond, out, indent + 2);
        }
        if (fs->update) {
            pad(out, indent + 1);
            out << "Update:\n";
            dumpExpr(*fs->update, out, indent + 2);
        }
        pad(out, indent + 1);
        out << "Body:\n";
        dumpStmt(*fs->body, out, indent + 2);
    } else if (dynamic_cast<const BreakStmt*>(&stmt)) {
        out << "Break\n";
    } else if (dynamic_cast<const ContinueStmt*>(&stmt)) {
        out << "Continue\n";
    } else if (auto* rs = dynamic_cast<const ReturnStmt*>(&stmt)) {
        out << "Return\n";
        if (rs->value) dumpExpr(*rs->value, out, indent + 1);
    }
}

} // namespace

std::string dumpAst(const Program& program) {
    std::ostringstream out;
    out << "Program\n";
    for (const auto& fn : program.functions) {
        pad(out, 1);
        out << "Function " << fn.name << "(";
        for (size_t i = 0; i < fn.params.size(); ++i) {
            if (i > 0) out << ", ";
            out << valueTypeName(fn.params[i].type) << " $" << fn.params[i].name;
        }
        out << ") -> " << valueTypeName(fn.inferredReturnType) << "\n";
        for (const auto& hv : fn.hoistedVars) {
            pad(out, 2);
            out << "[hoisted] " << valueTypeName(hv.type) << " $" << hv.name << "\n";
        }
        for (const auto& s : fn.body) dumpStmt(*s, out, 2);
    }
    if (!program.hoistedVars.empty()) {
        for (const auto& hv : program.hoistedVars) {
            pad(out, 1);
            out << "[hoisted main] " << valueTypeName(hv.type) << " $" << hv.name << "\n";
        }
    }
    for (const auto& s : program.statements) {
        dumpStmt(*s, out, 1);
    }
    return out.str();
}

} // namespace php2cpp
