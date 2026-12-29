#include "semantic.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>

namespace php2cpp {
namespace {

bool isNumeric(ValueType t) {
    return t == ValueType::Int || t == ValueType::Double;
}

bool isKnown(ValueType t) {
    return t != ValueType::Unknown && t != ValueType::Auto;
}

} // namespace

void SemanticAnalyzer::registerBuiltins() {
    functions_["abs"] = {{ValueType::Double}, ValueType::Double, true, false};
    functions_["sqrt"] = {{ValueType::Double}, ValueType::Double, true, false};
    functions_["pow"] = {{ValueType::Double, ValueType::Double}, ValueType::Double, true, false};
    functions_["strlen"] = {{ValueType::String}, ValueType::Int, true, false};
    functions_["min"] = {{}, ValueType::Double, true, true};
    functions_["max"] = {{}, ValueType::Double, true, true};
}

bool SemanticAnalyzer::isBlockActive(int blockId) const {
    if (blockId == 0) return true;
    return std::find(blockStack_.begin(), blockStack_.end(), blockId) != blockStack_.end();
}

void SemanticAnalyzer::maybeHoist(const std::string& name, VarInfo& info) {
    if (info.depth > 0 && !isBlockActive(info.blockId) && !info.isHoisted) {
        info.isHoisted = true;
        info.isForInitLocal = false;
        if (currentHoisted_) {
            auto it = std::find_if(currentHoisted_->begin(), currentHoisted_->end(),
                                   [&](const HoistedVar& h) { return h.name == name; });
            if (it == currentHoisted_->end()) {
                currentHoisted_->push_back({name, isKnown(info.type) ? info.type : ValueType::Int});
            }
        }
        // Mark corresponding symbol record as hoisted
        for (auto& rec : allSymbols_) {
            if (rec.scopeName == currentScopeName_ && rec.name == name) {
                rec.isHoisted = true;
            }
        }
    }
}

void SemanticAnalyzer::recordSymbol(const std::string& name, const VarInfo& info) {
    for (auto& rec : allSymbols_) {
        if (rec.scopeName == currentScopeName_ && rec.name == name) {
            rec.type = info.type;
            rec.isHoisted = info.isHoisted;
            return;
        }
    }
    allSymbols_.push_back({currentScopeName_, name, info.type, info.declLine, info.isParam, info.isHoisted});
}

void SemanticAnalyzer::analyze(Program& program) {
    functions_.clear();
    allSymbols_.clear();
    registerBuiltins();

    // First pass: register user-defined function signatures
    for (const auto& fn : program.functions) {
        if (functions_.count(fn.name)) {
            throw SemanticError("Funcion '" + fn.name + "' ya declarada", fn.line, fn.col);
        }
        FuncSig sig;
        for (const auto& p : fn.params) {
            sig.paramTypes.push_back(p.type);
        }
        sig.returnType = fn.declaredReturnType;
        functions_[fn.name] = std::move(sig);
    }

    // Analyze each user function
    for (auto& fn : program.functions) {
        analyzeFunction(fn);
    }

    // Analyze main script
    currentVars_.clear();
    program.hoistedVars.clear();
    currentHoisted_ = &program.hoistedVars;
    currentScopeName_ = "main";
    blockStack_.clear();
    loopDepth_ = 0;
    inFunction_ = false;
    currentFuncDeclaredReturn_ = ValueType::Auto;
    currentFuncObservedReturn_ = ValueType::Void;

    for (auto& stmt : program.statements) {
        analyzeStmt(*stmt);
    }

    // Update hoisted var types in case any widened during analysis
    for (auto& hv : program.hoistedVars) {
        auto it = currentVars_.find(hv.name);
        if (it != currentVars_.end() && isKnown(it->second.type)) {
            hv.type = it->second.type;
        }
    }
    currentHoisted_ = nullptr;
}

void SemanticAnalyzer::analyzeFunction(FunctionDecl& fn) {
    currentVars_.clear();
    fn.hoistedVars.clear();
    currentHoisted_ = &fn.hoistedVars;
    currentScopeName_ = fn.name;
    blockStack_.clear();
    loopDepth_ = 0;
    inFunction_ = true;
    currentFuncDeclaredReturn_ = fn.declaredReturnType;
    currentFuncObservedReturn_ = ValueType::Void;
    sawValueReturn_ = false;
    sawVoidReturn_ = false;

    for (const auto& p : fn.params) {
        if (currentVars_.count(p.name)) {
            throw SemanticError("Parametro duplicado '$" + p.name + "' en funcion '" + fn.name + "'",
                                p.line, p.col);
        }
        VarInfo vi;
        vi.type = p.type;
        vi.depth = 0;
        vi.declLine = p.line;
        vi.isParam = true;
        vi.blockId = 0;
        currentVars_[p.name] = vi;
        recordSymbol(p.name, vi);
    }

    for (auto& stmt : fn.body) {
        analyzeStmt(*stmt);
    }

    if (fn.declaredReturnType != ValueType::Auto) {
        fn.inferredReturnType = fn.declaredReturnType;
    } else if (!sawValueReturn_) {
        fn.inferredReturnType = ValueType::Void;
    } else {
        fn.inferredReturnType = currentFuncObservedReturn_;
    }

    // Sync signature return type for subsequent callers
    functions_[fn.name].returnType = fn.inferredReturnType;

    for (auto& hv : fn.hoistedVars) {
        auto it = currentVars_.find(hv.name);
        if (it != currentVars_.end() && isKnown(it->second.type)) {
            hv.type = it->second.type;
        }
    }
    currentHoisted_ = nullptr;
}

void SemanticAnalyzer::analyzeStmt(Stmt& stmt, bool /*allowForLocal*/) {
    if (auto* es = dynamic_cast<ExprStmt*>(&stmt)) {
        analyzeExpr(*es->expr, false);
    } else if (auto* ec = dynamic_cast<EchoStmt*>(&stmt)) {
        for (auto& arg : ec->args) {
            analyzeExpr(*arg, false);
        }
    } else if (auto* blk = dynamic_cast<BlockStmt*>(&stmt)) {
        int id = nextBlockId_++;
        blockStack_.push_back(id);
        for (auto& s : blk->statements) {
            analyzeStmt(*s);
        }
        blockStack_.pop_back();
    } else if (auto* ifs = dynamic_cast<IfStmt*>(&stmt)) {
        analyzeExpr(*ifs->cond, false);
        {
            int id = nextBlockId_++;
            blockStack_.push_back(id);
            analyzeStmt(*ifs->thenBranch);
            blockStack_.pop_back();
        }
        if (ifs->elseBranch) {
            int id = nextBlockId_++;
            blockStack_.push_back(id);
            analyzeStmt(*ifs->elseBranch);
            blockStack_.pop_back();
        }
    } else if (auto* ws = dynamic_cast<WhileStmt*>(&stmt)) {
        analyzeExpr(*ws->cond, false);
        loopDepth_++;
        int id = nextBlockId_++;
        blockStack_.push_back(id);
        analyzeStmt(*ws->body);
        blockStack_.pop_back();
        loopDepth_--;
    } else if (auto* dws = dynamic_cast<DoWhileStmt*>(&stmt)) {
        loopDepth_++;
        int id = nextBlockId_++;
        blockStack_.push_back(id);
        analyzeStmt(*dws->body);
        blockStack_.pop_back();
        loopDepth_--;
        analyzeExpr(*dws->cond, false);
    } else if (auto* fs = dynamic_cast<ForStmt*>(&stmt)) {
        int id = nextBlockId_++;
        blockStack_.push_back(id);
        if (fs->init) {
            analyzeExpr(*fs->init, true);
        }
        if (fs->cond) {
            analyzeExpr(*fs->cond, false);
        }
        if (fs->update) {
            analyzeExpr(*fs->update, false);
        }
        loopDepth_++;
        analyzeStmt(*fs->body);
        loopDepth_--;
        blockStack_.pop_back();
    } else if (auto* br = dynamic_cast<BreakStmt*>(&stmt)) {
        if (loopDepth_ == 0) {
            throw SemanticError("'break' solo puede usarse dentro de un bucle", br->line, br->col);
        }
    } else if (auto* ct = dynamic_cast<ContinueStmt*>(&stmt)) {
        if (loopDepth_ == 0) {
            throw SemanticError("'continue' solo puede usarse dentro de un bucle", ct->line, ct->col);
        }
    } else if (auto* ret = dynamic_cast<ReturnStmt*>(&stmt)) {
        if (!inFunction_) {
            throw SemanticError("'return' solo puede usarse dentro de una funcion", ret->line, ret->col);
        }
        if (ret->value) {
            ValueType rt = analyzeExpr(*ret->value, false);
            if (currentFuncDeclaredReturn_ == ValueType::Void) {
                throw SemanticError("Una funcion declarada 'void' no puede retornar un valor",
                                    ret->line, ret->col);
            }
            sawValueReturn_ = true;
            if (currentFuncObservedReturn_ == ValueType::Void) {
                currentFuncObservedReturn_ = (rt == ValueType::Unknown ? ValueType::Auto : rt);
            } else if (currentFuncObservedReturn_ != rt) {
                if (isNumeric(currentFuncObservedReturn_) && isNumeric(rt)) {
                    currentFuncObservedReturn_ = ValueType::Double;
                } else {
                    currentFuncObservedReturn_ = ValueType::Auto;
                }
            }
        } else {
            sawVoidReturn_ = true;
            if (currentFuncDeclaredReturn_ != ValueType::Auto &&
                currentFuncDeclaredReturn_ != ValueType::Void) {
                throw SemanticError("Se esperaba un valor de retorno de tipo '" +
                                        valueTypeName(currentFuncDeclaredReturn_) + "'",
                                    ret->line, ret->col);
            }
        }
    }
}

ValueType SemanticAnalyzer::analyzeExpr(Expr& expr, bool forInitSlot) {
    if (auto* lit = dynamic_cast<LiteralExpr*>(&expr)) {
        lit->inferredType = lit->valueType;
        return lit->valueType;
    }

    if (auto* var = dynamic_cast<VarExpr*>(&expr)) {
        auto it = currentVars_.find(var->name);
        if (it == currentVars_.end()) {
            throw SemanticError("Variable '$" + var->name + "' usada antes de ser asignada",
                                var->line, var->col);
        }
        maybeHoist(var->name, it->second);
        var->inferredType = it->second.type;
        return it->second.type;
    }

    if (auto* un = dynamic_cast<UnaryExpr*>(&expr)) {
        ValueType t = analyzeExpr(*un->operand, false);
        if (un->op == "!") {
            un->inferredType = ValueType::Bool;
            return ValueType::Bool;
        }
        if (t != ValueType::Auto && t != ValueType::Unknown && !isNumeric(t) && t != ValueType::Bool) {
            throw SemanticError("Operador unario '" + un->op + "' requiere un valor numerico",
                                un->line, un->col);
        }
        un->inferredType = (t == ValueType::Double) ? ValueType::Double : ValueType::Int;
        return un->inferredType;
    }

    if (auto* up = dynamic_cast<UpdateExpr*>(&expr)) {
        auto it = currentVars_.find(up->name);
        if (it == currentVars_.end()) {
            throw SemanticError("Variable '$" + up->name + "' usada antes de ser asignada",
                                up->line, up->col);
        }
        maybeHoist(up->name, it->second);
        if (it->second.type != ValueType::Auto && !isNumeric(it->second.type)) {
            throw SemanticError("Operador '" + up->op + "' requiere una variable numerica ($" +
                                    up->name + " es " + valueTypeName(it->second.type) + ")",
                                up->line, up->col);
        }
        up->inferredType = it->second.type;
        return it->second.type;
    }

    if (auto* bin = dynamic_cast<BinaryExpr*>(&expr)) {
        ValueType lt = analyzeExpr(*bin->left, false);
        ValueType rt = analyzeExpr(*bin->right, false);

        if (bin->op == ".") {
            bin->inferredType = ValueType::String;
            return ValueType::String;
        }
        if (bin->op == "&&" || bin->op == "||" ||
            bin->op == "==" || bin->op == "!=" ||
            bin->op == "===" || bin->op == "!==" ||
            bin->op == "<" || bin->op == "<=" ||
            bin->op == ">" || bin->op == ">=") {
            bin->inferredType = ValueType::Bool;
            return ValueType::Bool;
        }
        // Arithmetic: + - * / %
        if (bin->op == "/" || bin->op == "%") {
            if (auto* rlit = dynamic_cast<LiteralExpr*>(bin->right.get())) {
                if ((rlit->valueType == ValueType::Int && std::get<long long>(rlit->value) == 0) ||
                    (rlit->valueType == ValueType::Double && std::get<double>(rlit->value) == 0.0)) {
                    throw SemanticError("Division o modulo por cero detectado", bin->line, bin->col);
                }
            }
        }
        if ((isKnown(lt) && lt != ValueType::Auto && !isNumeric(lt)) ||
            (isKnown(rt) && rt != ValueType::Auto && !isNumeric(rt))) {
            throw SemanticError("Operador aritmetico '" + bin->op + "' requiere operandos numericos",
                                bin->line, bin->col);
        }
        if (lt == ValueType::Auto || rt == ValueType::Auto) {
            bin->inferredType = ValueType::Auto;
            return ValueType::Auto;
        }
        if (bin->op == "%") {
            bin->inferredType = ValueType::Int;
        } else if (lt == ValueType::Double || rt == ValueType::Double) {
            bin->inferredType = ValueType::Double;
        } else {
            bin->inferredType = ValueType::Int;
        }
        return bin->inferredType;
    }

    if (auto* asg = dynamic_cast<AssignExpr*>(&expr)) {
        ValueType vt = analyzeExpr(*asg->value, false);
        auto it = currentVars_.find(asg->name);

        if (asg->op != "=") {
            if (it == currentVars_.end()) {
                throw SemanticError("Variable '$" + asg->name + "' usada con '" + asg->op +
                                        "' antes de ser asignada",
                                    asg->line, asg->col);
            }
            maybeHoist(asg->name, it->second);
            if (asg->op == ".=") {
                if (it->second.type != ValueType::String && it->second.type != ValueType::Auto) {
                    throw SemanticError("Operador '.=' requiere una variable string ($" +
                                            asg->name + " es " + valueTypeName(it->second.type) + ")",
                                        asg->line, asg->col);
                }
                asg->inferredType = ValueType::String;
                return ValueType::String;
            }
            if (it->second.type != ValueType::Auto && !isNumeric(it->second.type)) {
                throw SemanticError("Operador '" + asg->op + "' requiere una variable numerica ($" +
                                        asg->name + " es " + valueTypeName(it->second.type) + ")",
                                    asg->line, asg->col);
            }
            if (isKnown(vt) && vt != ValueType::Auto && !isNumeric(vt)) {
                throw SemanticError("Operador '" + asg->op + "' requiere un operando numerico",
                                    asg->line, asg->col);
            }
            asg->inferredType = it->second.type;
            return it->second.type;
        }

        // Plain assignment '='
        if (it == currentVars_.end()) {
            ValueType resolved = (vt == ValueType::Unknown) ? ValueType::Int : vt;
            VarInfo vi;
            vi.type = resolved;
            vi.depth = static_cast<int>(blockStack_.size());
            vi.declLine = asg->line;
            vi.isParam = false;
            vi.isHoisted = false;
            vi.isForInitLocal = forInitSlot;
            vi.blockId = blockStack_.empty() ? 0 : blockStack_.back();
            currentVars_[asg->name] = vi;

            asg->isDeclaration = true;
            asg->declaredType = resolved;
            asg->inferredType = resolved;
            recordSymbol(asg->name, vi);
            return resolved;
        }

        // Reassignment to existing variable
        maybeHoist(asg->name, it->second);
        ValueType existing = it->second.type;
        if (existing != ValueType::Auto && vt != ValueType::Auto && vt != ValueType::Unknown &&
            existing != vt) {
            if (existing == ValueType::Int && vt == ValueType::Double) {
                throw SemanticError("No se puede asignar 'double' a '$" + asg->name +
                                        "' inferida como 'int' (inicialicela como decimal, p. ej. 0.0)",
                                    asg->line, asg->col);
            }
            if (!(existing == ValueType::Double && vt == ValueType::Int)) {
                throw SemanticError("Tipo incompatible al asignar '" + valueTypeName(vt) +
                                        "' a '$" + asg->name + "' de tipo '" +
                                        valueTypeName(existing) + "'",
                                    asg->line, asg->col);
            }
        }
        asg->isDeclaration = false;
        asg->inferredType = existing;
        return existing;
    }

    if (auto* call = dynamic_cast<CallExpr*>(&expr)) {
        std::vector<ValueType> argTypes;
        for (auto& a : call->args) {
            argTypes.push_back(analyzeExpr(*a, false));
        }
        auto it = functions_.find(call->name);
        if (it == functions_.end()) {
            throw SemanticError("Funcion no declarada: '" + call->name + "'", call->line, call->col);
        }
        const FuncSig& sig = it->second;
        if (sig.variadicMinMax) {
            if (argTypes.size() != 2) {
                throw SemanticError("La funcion '" + call->name + "' requiere exactamente 2 argumentos",
                                    call->line, call->col);
            }
            bool anyDouble = (argTypes[0] == ValueType::Double || argTypes[1] == ValueType::Double);
            call->inferredType = anyDouble ? ValueType::Double : ValueType::Int;
            return call->inferredType;
        }
        if (argTypes.size() != sig.paramTypes.size()) {
            throw SemanticError("La funcion '" + call->name + "' espera " +
                                    std::to_string(sig.paramTypes.size()) + " argumento(s), recibio " +
                                    std::to_string(argTypes.size()),
                                call->line, call->col);
        }
        if (call->name == "abs" && argTypes[0] == ValueType::Int) {
            call->inferredType = ValueType::Int;
        } else {
            call->inferredType = sig.returnType;
        }
        return call->inferredType;
    }

    return ValueType::Unknown;
}

std::string SemanticAnalyzer::dumpSymbols() const {
    std::ostringstream out;
    out << std::left << std::setw(14) << "AMBITO"
        << std::setw(18) << "VARIABLE"
        << std::setw(10) << "TIPO"
        << std::setw(8) << "LINEA"
        << "NOTAS\n";
    out << std::string(60, '-') << "\n";
    for (const auto& s : allSymbols_) {
        std::string notes;
        if (s.isParam) notes += "param";
        if (s.isHoisted) {
            if (!notes.empty()) notes += ", ";
            notes += "hoisted";
        }
        if (notes.empty()) notes = "local";
        out << std::left << std::setw(14) << s.scopeName
            << std::setw(18) << ("$" + s.name)
            << std::setw(10) << valueTypeName(s.type)
            << std::setw(8) << s.declLine
            << notes << "\n";
    }
    return out.str();
}

} // namespace php2cpp
