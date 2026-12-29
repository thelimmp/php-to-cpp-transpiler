#pragma once

#include "ast.hpp"

#include <string>

namespace php2cpp {

struct OptStats {
    int constantsFolded = 0;
    int algebraicSimplifications = 0;
    int deadBranchesEliminated = 0;
    int deadLoopsEliminated = 0;

    int total() const {
        return constantsFolded + algebraicSimplifications +
               deadBranchesEliminated + deadLoopsEliminated;
    }
    std::string summary() const;
};

class Optimizer {
public:
    OptStats optimize(Program& program);

private:
    OptStats stats_;

    void optimizeBlock(std::vector<StmtPtr>& stmts);
    StmtPtr optimizeStmt(StmtPtr stmt);
    ExprPtr optimizeExpr(ExprPtr expr);
    bool isLiteralBool(const Expr& e, bool& out) const;
    bool isLiteralInt(const Expr& e, long long& out) const;
    bool isLiteralDouble(const Expr& e, double& out) const;
    bool isLiteralNumber(const Expr& e, double& out) const;
    bool isZero(const Expr& e) const;
    bool isOne(const Expr& e) const;
};

} // namespace php2cpp
