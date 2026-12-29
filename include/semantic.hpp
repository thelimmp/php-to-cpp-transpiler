#pragma once

#include "ast.hpp"

#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace php2cpp {

class SemanticError : public std::runtime_error {
public:
    int line;
    int col;
    SemanticError(const std::string& msg, int line_, int col_)
        : std::runtime_error("Error semantico [" + std::to_string(line_) + ":" +
                             std::to_string(col_) + "]: " + msg),
          line(line_),
          col(col_) {}
};

struct SymbolRecord {
    std::string scopeName;
    std::string name;
    ValueType type = ValueType::Unknown;
    int declLine = 1;
    bool isParam = false;
    bool isHoisted = false;
};

class SemanticAnalyzer {
public:
    void analyze(Program& program);
    const std::vector<SymbolRecord>& symbols() const { return allSymbols_; }
    std::string dumpSymbols() const;

private:
    struct VarInfo {
        ValueType type = ValueType::Unknown;
        int depth = 0;            // block depth where assigned (0 = function/main body)
        int declLine = 1;
        bool isParam = false;
        bool isHoisted = false;
        bool isForInitLocal = false;
        int blockId = 0;          // unique id of block where first assigned
    };

    struct FuncSig {
        std::vector<ValueType> paramTypes;
        ValueType returnType = ValueType::Auto;
        bool isBuiltin = false;
        bool variadicMinMax = false;
    };

    std::unordered_map<std::string, FuncSig> functions_;
    std::unordered_map<std::string, VarInfo> currentVars_;
    std::vector<HoistedVar>* currentHoisted_ = nullptr;
    std::vector<SymbolRecord> allSymbols_;
    std::string currentScopeName_ = "main";
    std::vector<int> blockStack_;
    int nextBlockId_ = 1;
    int loopDepth_ = 0;
    bool inFunction_ = false;
    ValueType currentFuncDeclaredReturn_ = ValueType::Auto;
    ValueType currentFuncObservedReturn_ = ValueType::Void;
    bool sawValueReturn_ = false;
    bool sawVoidReturn_ = false;

    void registerBuiltins();
    bool isBlockActive(int blockId) const;
    void maybeHoist(const std::string& name, VarInfo& info);
    void recordSymbol(const std::string& name, const VarInfo& info);

    void analyzeFunction(FunctionDecl& fn);
    void analyzeStmt(Stmt& stmt, bool allowForLocal = false);
    ValueType analyzeExpr(Expr& expr, bool forInitSlot = false);
};

} // namespace php2cpp
