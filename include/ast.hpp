#pragma once

#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace php2cpp {

enum class ValueType {
    Unknown,
    Int,
    Double,
    String,
    Bool,
    Void,
    Auto
};

std::string valueTypeName(ValueType t);
std::string cppTypeName(ValueType t, bool useNamespaceStd);

struct Expr;
struct Stmt;
using ExprPtr = std::unique_ptr<Expr>;
using StmtPtr = std::unique_ptr<Stmt>;

using LiteralValue = std::variant<long long, double, std::string, bool>;

struct Expr {
    int line = 1;
    int col = 1;
    ValueType inferredType = ValueType::Unknown;
    virtual ~Expr() = default;
};

struct LiteralExpr : Expr {
    ValueType valueType = ValueType::Int;
    LiteralValue value;
    bool isPhpEol = false;

    LiteralExpr(ValueType t, LiteralValue v, int line_, int col_, bool eol = false)
        : valueType(t), value(std::move(v)), isPhpEol(eol) {
        line = line_;
        col = col_;
        inferredType = t;
    }
};

struct VarExpr : Expr {
    std::string name;
    VarExpr(std::string n, int line_, int col_) : name(std::move(n)) {
        line = line_;
        col = col_;
    }
};

struct UnaryExpr : Expr {
    std::string op;
    ExprPtr operand;
    UnaryExpr(std::string op_, ExprPtr operand_, int line_, int col_)
        : op(std::move(op_)), operand(std::move(operand_)) {
        line = line_;
        col = col_;
    }
};

struct UpdateExpr : Expr {
    std::string op;   // "++" or "--"
    std::string name; // variable name without '$'
    bool isPrefix = false;
    UpdateExpr(std::string op_, std::string name_, bool prefix_, int line_, int col_)
        : op(std::move(op_)), name(std::move(name_)), isPrefix(prefix_) {
        line = line_;
        col = col_;
    }
};

struct BinaryExpr : Expr {
    std::string op;
    ExprPtr left;
    ExprPtr right;
    BinaryExpr(std::string op_, ExprPtr l, ExprPtr r, int line_, int col_)
        : op(std::move(op_)), left(std::move(l)), right(std::move(r)) {
        line = line_;
        col = col_;
    }
};

struct AssignExpr : Expr {
    std::string name; // variable name without '$'
    std::string op;   // "=", "+=", "-=", "*=", "/=", "%=", ".="
    ExprPtr value;
    bool isDeclaration = false;
    bool isHoisted = false;
    ValueType declaredType = ValueType::Unknown;

    AssignExpr(std::string n, std::string op_, ExprPtr v, int line_, int col_)
        : name(std::move(n)), op(std::move(op_)), value(std::move(v)) {
        line = line_;
        col = col_;
    }
};

struct CallExpr : Expr {
    std::string name;
    std::vector<ExprPtr> args;
    CallExpr(std::string n, std::vector<ExprPtr> a, int line_, int col_)
        : name(std::move(n)), args(std::move(a)) {
        line = line_;
        col = col_;
    }
};

struct Stmt {
    int line = 1;
    int col = 1;
    virtual ~Stmt() = default;
};

struct ExprStmt : Stmt {
    ExprPtr expr;
    ExprStmt(ExprPtr e, int line_, int col_) : expr(std::move(e)) {
        line = line_;
        col = col_;
    }
};

struct EchoStmt : Stmt {
    std::vector<ExprPtr> args;
    EchoStmt(std::vector<ExprPtr> a, int line_, int col_) : args(std::move(a)) {
        line = line_;
        col = col_;
    }
};

struct BlockStmt : Stmt {
    std::vector<StmtPtr> statements;
    BlockStmt(std::vector<StmtPtr> s, int line_, int col_) : statements(std::move(s)) {
        line = line_;
        col = col_;
    }
};

struct IfStmt : Stmt {
    ExprPtr cond;
    StmtPtr thenBranch;
    StmtPtr elseBranch;
    IfStmt(ExprPtr c, StmtPtr t, StmtPtr e, int line_, int col_)
        : cond(std::move(c)), thenBranch(std::move(t)), elseBranch(std::move(e)) {
        line = line_;
        col = col_;
    }
};

struct WhileStmt : Stmt {
    ExprPtr cond;
    StmtPtr body;
    WhileStmt(ExprPtr c, StmtPtr b, int line_, int col_)
        : cond(std::move(c)), body(std::move(b)) {
        line = line_;
        col = col_;
    }
};

struct DoWhileStmt : Stmt {
    StmtPtr body;
    ExprPtr cond;
    DoWhileStmt(StmtPtr b, ExprPtr c, int line_, int col_)
        : body(std::move(b)), cond(std::move(c)) {
        line = line_;
        col = col_;
    }
};

struct ForStmt : Stmt {
    ExprPtr init;
    ExprPtr cond;
    ExprPtr update;
    StmtPtr body;
    ForStmt(ExprPtr i, ExprPtr c, ExprPtr u, StmtPtr b, int line_, int col_)
        : init(std::move(i)), cond(std::move(c)), update(std::move(u)), body(std::move(b)) {
        line = line_;
        col = col_;
    }
};

struct BreakStmt : Stmt {
    BreakStmt(int line_, int col_) {
        line = line_;
        col = col_;
    }
};

struct ContinueStmt : Stmt {
    ContinueStmt(int line_, int col_) {
        line = line_;
        col = col_;
    }
};

struct ReturnStmt : Stmt {
    ExprPtr value;
    ReturnStmt(ExprPtr v, int line_, int col_) : value(std::move(v)) {
        line = line_;
        col = col_;
    }
};

struct ParamDecl {
    std::string name;
    ValueType type = ValueType::Auto;
    int line = 1;
    int col = 1;
};

struct HoistedVar {
    std::string name;
    ValueType type = ValueType::Int;
};

struct FunctionDecl {
    std::string name;
    std::vector<ParamDecl> params;
    ValueType declaredReturnType = ValueType::Auto;
    ValueType inferredReturnType = ValueType::Void;
    std::vector<StmtPtr> body;
    std::vector<HoistedVar> hoistedVars;
    int line = 1;
    int col = 1;
};

struct Program {
    std::vector<FunctionDecl> functions;
    std::vector<StmtPtr> statements;
    std::vector<HoistedVar> hoistedVars;
};

std::string dumpAst(const Program& program);

} // namespace php2cpp
