#include "codegen.hpp"

#include <iomanip>
#include <sstream>
#include <vector>

namespace php2cpp {
namespace {

struct Needs {
    bool cmath = false;
    bool algorithm = false;
    bool sstream = false;
    bool stringHeader = false;
    bool phpStrHelper = false;
};

std::string escapeCppString(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (char c : s) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\t': out += "\\t"; break;
            case '\r': out += "\\r"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

std::string formatDouble(double v) {
    std::ostringstream oss;
    oss << std::setprecision(12) << std::defaultfloat << v;
    std::string s = oss.str();
    if (s.find('.') == std::string::npos && s.find('e') == std::string::npos &&
        s.find('E') == std::string::npos) {
        s += ".0";
    }
    return s;
}

void flattenConcat(const Expr& expr, std::vector<const Expr*>& out) {
    if (auto* bin = dynamic_cast<const BinaryExpr*>(&expr)) {
        if (bin->op == ".") {
            flattenConcat(*bin->left, out);
            flattenConcat(*bin->right, out);
            return;
        }
    }
    out.push_back(&expr);
}

bool exprEndsWithNewline(const Expr& expr) {
    std::vector<const Expr*> parts;
    flattenConcat(expr, parts);
    if (parts.empty()) return false;
    if (auto* lit = dynamic_cast<const LiteralExpr*>(parts.back())) {
        if (lit->isPhpEol) return true;
        if (lit->valueType == ValueType::String) {
            const auto& s = std::get<std::string>(lit->value);
            return !s.empty() && s.back() == '\n';
        }
    }
    return false;
}

void scanExprNeeds(const Expr& expr, Needs& needs, bool inEchoConcat = false) {
    if (auto* lit = dynamic_cast<const LiteralExpr*>(&expr)) {
        if (lit->valueType == ValueType::String) needs.stringHeader = true;
        return;
    }
    if (auto* un = dynamic_cast<const UnaryExpr*>(&expr)) {
        scanExprNeeds(*un->operand, needs);
        return;
    }
    if (auto* bin = dynamic_cast<const BinaryExpr*>(&expr)) {
        if (bin->op == ".") {
            needs.stringHeader = true;
            if (!inEchoConcat) {
                needs.phpStrHelper = true;
                needs.sstream = true;
            }
            scanExprNeeds(*bin->left, needs, inEchoConcat);
            scanExprNeeds(*bin->right, needs, inEchoConcat);
            return;
        }
        scanExprNeeds(*bin->left, needs);
        scanExprNeeds(*bin->right, needs);
        return;
    }
    if (auto* asg = dynamic_cast<const AssignExpr*>(&expr)) {
        if (asg->declaredType == ValueType::String) needs.stringHeader = true;
        if (asg->op == ".=") {
            needs.stringHeader = true;
            if (asg->value->inferredType != ValueType::String) {
                needs.phpStrHelper = true;
                needs.sstream = true;
            }
        }
        scanExprNeeds(*asg->value, needs);
        return;
    }
    if (auto* call = dynamic_cast<const CallExpr*>(&expr)) {
        if (call->name == "abs" || call->name == "sqrt" || call->name == "pow") needs.cmath = true;
        if (call->name == "min" || call->name == "max") needs.algorithm = true;
        if (call->name == "strlen") needs.stringHeader = true;
        for (const auto& a : call->args) scanExprNeeds(*a, needs);
    }
}

void scanStmtNeeds(const Stmt& stmt, Needs& needs) {
    if (auto* es = dynamic_cast<const ExprStmt*>(&stmt)) {
        scanExprNeeds(*es->expr, needs);
    } else if (auto* ec = dynamic_cast<const EchoStmt*>(&stmt)) {
        for (const auto& a : ec->args) scanExprNeeds(*a, needs, true);
    } else if (auto* blk = dynamic_cast<const BlockStmt*>(&stmt)) {
        for (const auto& s : blk->statements) scanStmtNeeds(*s, needs);
    } else if (auto* ifs = dynamic_cast<const IfStmt*>(&stmt)) {
        scanExprNeeds(*ifs->cond, needs);
        scanStmtNeeds(*ifs->thenBranch, needs);
        if (ifs->elseBranch) scanStmtNeeds(*ifs->elseBranch, needs);
    } else if (auto* ws = dynamic_cast<const WhileStmt*>(&stmt)) {
        scanExprNeeds(*ws->cond, needs);
        scanStmtNeeds(*ws->body, needs);
    } else if (auto* dws = dynamic_cast<const DoWhileStmt*>(&stmt)) {
        scanStmtNeeds(*dws->body, needs);
        scanExprNeeds(*dws->cond, needs);
    } else if (auto* fs = dynamic_cast<const ForStmt*>(&stmt)) {
        if (fs->init) scanExprNeeds(*fs->init, needs);
        if (fs->cond) scanExprNeeds(*fs->cond, needs);
        if (fs->update) scanExprNeeds(*fs->update, needs);
        scanStmtNeeds(*fs->body, needs);
    } else if (auto* rs = dynamic_cast<const ReturnStmt*>(&stmt)) {
        if (rs->value) scanExprNeeds(*rs->value, needs);
    }
}

std::string defaultValueFor(ValueType t) {
    switch (t) {
        case ValueType::Int: return "0";
        case ValueType::Double: return "0.0";
        case ValueType::Bool: return "false";
        case ValueType::String: return "\"\"";
        default: return "0";
    }
}

std::string mapOperator(const std::string& op) {
    if (op == "===") return "==";
    if (op == "!==") return "!=";
    if (op == ".=") return "+=";
    return op;
}

std::string emitExpr(const Expr& expr, const CodegenOptions& opts, bool topLevel = false);

std::string emitEchoPiece(const Expr& expr, const CodegenOptions& opts) {
    if (auto* lit = dynamic_cast<const LiteralExpr*>(&expr)) {
        if (lit->isPhpEol) return opts.useNamespaceStd ? "endl" : "std::endl";
        if (lit->valueType == ValueType::String) {
            return "\"" + escapeCppString(std::get<std::string>(lit->value)) + "\"";
        }
        if (lit->valueType == ValueType::Int) {
            return std::to_string(std::get<long long>(lit->value));
        }
        if (lit->valueType == ValueType::Double) {
            return formatDouble(std::get<double>(lit->value));
        }
        if (lit->valueType == ValueType::Bool) {
            return std::get<bool>(lit->value) ? "\"1\"" : "\"\"";
        }
    }
    return emitExpr(expr, opts, true);
}

std::string emitExpr(const Expr& expr, const CodegenOptions& opts, bool topLevel) {
    const std::string stdPrefix = opts.useNamespaceStd ? "" : "std::";

    if (auto* lit = dynamic_cast<const LiteralExpr*>(&expr)) {
        if (lit->isPhpEol) {
            return stdPrefix + "string(\"\\n\")";
        }
        if (lit->valueType == ValueType::Int) {
            return std::to_string(std::get<long long>(lit->value));
        }
        if (lit->valueType == ValueType::Double) {
            return formatDouble(std::get<double>(lit->value));
        }
        if (lit->valueType == ValueType::String) {
            return "\"" + escapeCppString(std::get<std::string>(lit->value)) + "\"";
        }
        if (lit->valueType == ValueType::Bool) {
            return std::get<bool>(lit->value) ? "true" : "false";
        }
    }

    if (auto* v = dynamic_cast<const VarExpr*>(&expr)) {
        return v->name;
    }

    if (auto* un = dynamic_cast<const UnaryExpr*>(&expr)) {
        std::string inner = emitExpr(*un->operand, opts, false);
        return topLevel ? (un->op + inner) : ("(" + un->op + inner + ")");
    }

    if (auto* up = dynamic_cast<const UpdateExpr*>(&expr)) {
        return up->isPrefix ? (up->op + up->name) : (up->name + up->op);
    }

    if (auto* bin = dynamic_cast<const BinaryExpr*>(&expr)) {
        if (bin->op == ".") {
            std::vector<const Expr*> parts;
            flattenConcat(*bin, parts);
            std::ostringstream oss;
            for (size_t i = 0; i < parts.size(); ++i) {
                if (i > 0) oss << " + ";
                if (auto* plit = dynamic_cast<const LiteralExpr*>(parts[i])) {
                    if (plit->valueType == ValueType::String && !plit->isPhpEol) {
                        if (i == 0) {
                            oss << stdPrefix << "string(\"" << escapeCppString(std::get<std::string>(plit->value)) << "\")";
                        } else {
                            oss << "\"" << escapeCppString(std::get<std::string>(plit->value)) << "\"";
                        }
                        continue;
                    }
                }
                if (parts[i]->inferredType == ValueType::String) {
                    oss << emitExpr(*parts[i], opts, true);
                } else {
                    oss << "php_str(" << emitExpr(*parts[i], opts, true) << ")";
                }
            }
            return topLevel ? oss.str() : ("(" + oss.str() + ")");
        }
        std::string op = mapOperator(bin->op);
        std::string exprStr = emitExpr(*bin->left, opts, false) + " " + op + " " +
                              emitExpr(*bin->right, opts, false);
        return topLevel ? exprStr : ("(" + exprStr + ")");
    }

    if (auto* asg = dynamic_cast<const AssignExpr*>(&expr)) {
        std::string rhs = emitExpr(*asg->value, opts, true);
        if (asg->op == ".=" && asg->value->inferredType != ValueType::String) {
            rhs = "php_str(" + rhs + ")";
        }
        if (asg->isDeclaration && !asg->isHoisted) {
            std::string typeStr = cppTypeName(asg->declaredType, opts.useNamespaceStd);
            return typeStr + " " + asg->name + " = " + rhs;
        }
        return asg->name + " " + mapOperator(asg->op) + " " + rhs;
    }

    if (auto* call = dynamic_cast<const CallExpr*>(&expr)) {
        if (call->name == "strlen") {
            return "static_cast<int>(" + emitExpr(*call->args[0], opts, true) + ".size())";
        }
        std::string name = call->name;
        if (call->name == "abs" || call->name == "sqrt" || call->name == "pow" ||
            call->name == "min" || call->name == "max") {
            name = stdPrefix + call->name;
        }
        std::ostringstream oss;
        oss << name << "(";
        for (size_t i = 0; i < call->args.size(); ++i) {
            if (i > 0) oss << ", ";
            if (call->name == "min" || call->name == "max") {
                if (call->inferredType == ValueType::Double &&
                    call->args[i]->inferredType == ValueType::Int) {
                    oss << "static_cast<double>(" << emitExpr(*call->args[i], opts, true) << ")";
                    continue;
                }
            }
            oss << emitExpr(*call->args[i], opts, true);
        }
        oss << ")";
        return oss.str();
    }

    return "0";
}

void emitStmt(const Stmt& stmt, std::ostringstream& out, int indent, const CodegenOptions& opts) {
    const std::string pad(static_cast<size_t>(indent) * 4, ' ');
    const std::string stdPrefix = opts.useNamespaceStd ? "" : "std::";

    if (auto* es = dynamic_cast<const ExprStmt*>(&stmt)) {
        out << pad << emitExpr(*es->expr, opts, true) << ";\n";
    } else if (auto* ec = dynamic_cast<const EchoStmt*>(&stmt)) {
        out << pad << stdPrefix << "cout";
        for (const auto& a : ec->args) {
            std::vector<const Expr*> parts;
            flattenConcat(*a, parts);
            for (const auto* part : parts) {
                out << " << " << emitEchoPiece(*part, opts);
            }
        }
        if (!opts.strictPhpEcho && !ec->args.empty() && !exprEndsWithNewline(*ec->args.back())) {
            out << " << " << stdPrefix << "endl";
        }
        out << ";\n";
    } else if (auto* blk = dynamic_cast<const BlockStmt*>(&stmt)) {
        out << pad << "{\n";
        for (const auto& s : blk->statements) emitStmt(*s, out, indent + 1, opts);
        out << pad << "}\n";
    } else if (auto* ifs = dynamic_cast<const IfStmt*>(&stmt)) {
        out << pad << "if (" << emitExpr(*ifs->cond, opts, true) << ") {\n";
        if (auto* tb = dynamic_cast<const BlockStmt*>(ifs->thenBranch.get())) {
            for (const auto& s : tb->statements) emitStmt(*s, out, indent + 1, opts);
        } else {
            emitStmt(*ifs->thenBranch, out, indent + 1, opts);
        }
        out << pad << "}";
        const Stmt* elsePtr = ifs->elseBranch.get();
        while (elsePtr) {
            if (auto* elif = dynamic_cast<const IfStmt*>(elsePtr)) {
                out << " else if (" << emitExpr(*elif->cond, opts, true) << ") {\n";
                if (auto* eb = dynamic_cast<const BlockStmt*>(elif->thenBranch.get())) {
                    for (const auto& s : eb->statements) emitStmt(*s, out, indent + 1, opts);
                } else {
                    emitStmt(*elif->thenBranch, out, indent + 1, opts);
                }
                out << pad << "}";
                elsePtr = elif->elseBranch.get();
            } else {
                out << " else {\n";
                if (auto* eb = dynamic_cast<const BlockStmt*>(elsePtr)) {
                    for (const auto& s : eb->statements) emitStmt(*s, out, indent + 1, opts);
                } else {
                    emitStmt(*elsePtr, out, indent + 1, opts);
                }
                out << pad << "}";
                elsePtr = nullptr;
            }
        }
        out << "\n";
    } else if (auto* ws = dynamic_cast<const WhileStmt*>(&stmt)) {
        out << pad << "while (" << emitExpr(*ws->cond, opts, true) << ") {\n";
        if (auto* wb = dynamic_cast<const BlockStmt*>(ws->body.get())) {
            for (const auto& s : wb->statements) emitStmt(*s, out, indent + 1, opts);
        } else {
            emitStmt(*ws->body, out, indent + 1, opts);
        }
        out << pad << "}\n";
    } else if (auto* dws = dynamic_cast<const DoWhileStmt*>(&stmt)) {
        out << pad << "do {\n";
        if (auto* db = dynamic_cast<const BlockStmt*>(dws->body.get())) {
            for (const auto& s : db->statements) emitStmt(*s, out, indent + 1, opts);
        } else {
            emitStmt(*dws->body, out, indent + 1, opts);
        }
        out << pad << "} while (" << emitExpr(*dws->cond, opts, true) << ");\n";
    } else if (auto* fs = dynamic_cast<const ForStmt*>(&stmt)) {
        std::string initStr = fs->init ? emitExpr(*fs->init, opts, true) : "";
        std::string condStr = fs->cond ? emitExpr(*fs->cond, opts, true) : "";
        std::string updStr = fs->update ? emitExpr(*fs->update, opts, true) : "";
        out << pad << "for (" << initStr << "; " << condStr << "; " << updStr << ") {\n";
        if (auto* fb = dynamic_cast<const BlockStmt*>(fs->body.get())) {
            for (const auto& s : fb->statements) emitStmt(*s, out, indent + 1, opts);
        } else {
            emitStmt(*fs->body, out, indent + 1, opts);
        }
        out << pad << "}\n";
    } else if (dynamic_cast<const BreakStmt*>(&stmt)) {
        out << pad << "break;\n";
    } else if (dynamic_cast<const ContinueStmt*>(&stmt)) {
        out << pad << "continue;\n";
    } else if (auto* rs = dynamic_cast<const ReturnStmt*>(&stmt)) {
        if (rs->value) {
            out << pad << "return " << emitExpr(*rs->value, opts, true) << ";\n";
        } else {
            out << pad << "return;\n";
        }
    }
}

} // namespace

std::string CppCodegen::generate(const Program& program, const CodegenOptions& opts) {
    Needs needs;
    for (const auto& fn : program.functions) {
        for (const auto& p : fn.params) {
            if (p.type == ValueType::String) needs.stringHeader = true;
        }
        for (const auto& hv : fn.hoistedVars) {
            if (hv.type == ValueType::String) needs.stringHeader = true;
        }
        for (const auto& s : fn.body) scanStmtNeeds(*s, needs);
    }
    for (const auto& hv : program.hoistedVars) {
        if (hv.type == ValueType::String) needs.stringHeader = true;
    }
    for (const auto& s : program.statements) scanStmtNeeds(*s, needs);

    std::ostringstream out;
    out << "// Generado automaticamente por php2cpp (transpilador PHP -> C++17)\n";
    if (needs.algorithm) out << "#include <algorithm>\n";
    if (needs.cmath) out << "#include <cmath>\n";
    out << "#include <iostream>\n";
    if (needs.sstream) out << "#include <sstream>\n";
    if (needs.stringHeader) out << "#include <string>\n";
    if (opts.useNamespaceStd) {
        out << "\nusing namespace std;\n";
    }
    out << "\n";

    if (needs.phpStrHelper) {
        const std::string sp = opts.useNamespaceStd ? "" : "std::";
        out << "template <typename T>\n"
            << "inline " << sp << "string php_str(const T& v) {\n"
            << "    " << sp << "ostringstream oss;\n"
            << "    oss << v;\n"
            << "    return oss.str();\n"
            << "}\n\n";
    }

    for (const auto& fn : program.functions) {
        bool hasAutoParam = false;
        for (const auto& p : fn.params) {
            if (p.type == ValueType::Auto) hasAutoParam = true;
        }
        if (hasAutoParam) {
            out << "template <";
            size_t tIdx = 0;
            bool first = true;
            for (const auto& p : fn.params) {
                if (p.type == ValueType::Auto) {
                    if (!first) out << ", ";
                    out << "typename T" << tIdx++;
                    first = false;
                }
            }
            out << ">\n";
        }
        out << cppTypeName(fn.inferredReturnType, opts.useNamespaceStd) << " " << fn.name << "(";
        size_t tIdx = 0;
        for (size_t i = 0; i < fn.params.size(); ++i) {
            if (i > 0) out << ", ";
            if (fn.params[i].type == ValueType::Auto) {
                out << "T" << tIdx++ << " " << fn.params[i].name;
            } else {
                out << cppTypeName(fn.params[i].type, opts.useNamespaceStd) << " " << fn.params[i].name;
            }
        }
        out << ") {\n";
        for (const auto& hv : fn.hoistedVars) {
            out << "    " << cppTypeName(hv.type, opts.useNamespaceStd) << " " << hv.name
                << " = " << defaultValueFor(hv.type) << ";\n";
        }
        for (const auto& s : fn.body) emitStmt(*s, out, 1, opts);
        out << "}\n\n";
    }

    out << "int main() {\n";
    for (const auto& hv : program.hoistedVars) {
        out << "    " << cppTypeName(hv.type, opts.useNamespaceStd) << " " << hv.name
            << " = " << defaultValueFor(hv.type) << ";\n";
    }
    for (const auto& s : program.statements) {
        emitStmt(*s, out, 1, opts);
    }
    out << "    return 0;\n";
    out << "}\n";

    return out.str();
}

} // namespace php2cpp
