#include "parser.hpp"

#include <cstdlib>

namespace php2cpp {

Parser::Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

bool Parser::isAtEnd() const {
    return peek().type == TokenType::Eof;
}

const Token& Parser::peek() const {
    return tokens_[pos_];
}

const Token& Parser::peekNext() const {
    if (pos_ + 1 >= tokens_.size()) return tokens_.back();
    return tokens_[pos_ + 1];
}

const Token& Parser::previous() const {
    return tokens_[pos_ - 1];
}

const Token& Parser::advance() {
    if (!isAtEnd()) pos_++;
    return previous();
}

bool Parser::check(TokenType type) const {
    return !isAtEnd() && peek().type == type;
}

bool Parser::match(TokenType type) {
    if (check(type)) {
        advance();
        return true;
    }
    return false;
}

const Token& Parser::expect(TokenType type, const std::string& msg) {
    if (check(type)) return advance();
    const Token& tok = peek();
    throw ParseError(msg + " (encontrado: '" + (tok.lexeme.empty() ? tokenTypeName(tok.type) : tok.lexeme) + "')",
                     tok.line, tok.col);
}

bool Parser::isTypeHint(TokenType type) const {
    return type == TokenType::TypeInt || type == TokenType::TypeFloat ||
           type == TokenType::TypeString || type == TokenType::TypeBool ||
           type == TokenType::TypeVoid;
}

ValueType Parser::tokenToValueType(TokenType type) const {
    switch (type) {
        case TokenType::TypeInt: return ValueType::Int;
        case TokenType::TypeFloat: return ValueType::Double;
        case TokenType::TypeString: return ValueType::String;
        case TokenType::TypeBool: return ValueType::Bool;
        case TokenType::TypeVoid: return ValueType::Void;
        default: return ValueType::Auto;
    }
}

Program Parser::parse() {
    Program prog;

    // Optional opening <?php tag
    match(TokenType::PhpOpen);

    while (!isAtEnd()) {
        if (match(TokenType::PhpClose)) {
            if (isAtEnd()) break;
            // Allow multiple <?php ... ?> blocks
            if (match(TokenType::PhpOpen)) continue;
            break;
        }
        if (check(TokenType::Function)) {
            prog.functions.push_back(parseFunctionDecl());
        } else {
            prog.statements.push_back(parseStatement());
        }
    }

    return prog;
}

FunctionDecl Parser::parseFunctionDecl() {
    const Token& fnTok = expect(TokenType::Function, "Se esperaba 'function'");
    const Token& nameTok = expect(TokenType::Identifier, "Se esperaba el nombre de la funcion");

    FunctionDecl fn;
    fn.name = nameTok.lexeme;
    fn.line = fnTok.line;
    fn.col = fnTok.col;

    expect(TokenType::LParen, "Se esperaba '(' despues del nombre de la funcion");
    if (!check(TokenType::RParen)) {
        do {
            ParamDecl p;
            if (isTypeHint(peek().type)) {
                ValueType ht = tokenToValueType(advance().type);
                if (ht == ValueType::Void) {
                    throw ParseError("Un parametro no puede tener tipo 'void'", previous().line, previous().col);
                }
                p.type = ht;
            }
            const Token& varTok = expect(TokenType::Variable, "Se esperaba un parametro '$nombre'");
            p.name = varTok.lexeme;
            p.line = varTok.line;
            p.col = varTok.col;
            fn.params.push_back(std::move(p));
        } while (match(TokenType::Comma));
    }
    expect(TokenType::RParen, "Se esperaba ')' despues de los parametros");

    if (match(TokenType::Colon)) {
        if (!isTypeHint(peek().type)) {
            throw ParseError("Se esperaba un tipo de retorno valido despues de ':'", peek().line, peek().col);
        }
        fn.declaredReturnType = tokenToValueType(advance().type);
    }

    expect(TokenType::LBrace, "Se esperaba '{' para iniciar el cuerpo de la funcion");
    while (!isAtEnd() && !check(TokenType::RBrace)) {
        fn.body.push_back(parseStatement());
    }
    expect(TokenType::RBrace, "Se esperaba '}' para cerrar el cuerpo de la funcion");
    return fn;
}

StmtPtr Parser::parseStatement() {
    if (check(TokenType::LBrace)) return parseBlock();
    if (check(TokenType::Echo)) return parseEcho();
    if (check(TokenType::If)) return parseIf();
    if (check(TokenType::While)) return parseWhile();
    if (check(TokenType::Do)) return parseDoWhile();
    if (check(TokenType::For)) return parseFor();
    if (check(TokenType::Break)) {
        const Token& tok = advance();
        expect(TokenType::Semicolon, "Se esperaba ';' despues de 'break'");
        return std::make_unique<BreakStmt>(tok.line, tok.col);
    }
    if (check(TokenType::Continue)) {
        const Token& tok = advance();
        expect(TokenType::Semicolon, "Se esperaba ';' despues de 'continue'");
        return std::make_unique<ContinueStmt>(tok.line, tok.col);
    }
    if (check(TokenType::Return)) return parseReturn();

    // Empty statement ';'
    if (match(TokenType::Semicolon)) {
        return std::make_unique<BlockStmt>(std::vector<StmtPtr>{}, previous().line, previous().col);
    }

    ExprPtr expr = parseExpression();
    int line = expr->line;
    int col = expr->col;
    expect(TokenType::Semicolon, "Se esperaba ';' al final de la sentencia");
    return std::make_unique<ExprStmt>(std::move(expr), line, col);
}

StmtPtr Parser::parseBlock() {
    const Token& lbrace = expect(TokenType::LBrace, "Se esperaba '{'");
    std::vector<StmtPtr> stmts;
    while (!isAtEnd() && !check(TokenType::RBrace)) {
        stmts.push_back(parseStatement());
    }
    expect(TokenType::RBrace, "Se esperaba '}' para cerrar el bloque");
    return std::make_unique<BlockStmt>(std::move(stmts), lbrace.line, lbrace.col);
}

StmtPtr Parser::parseEcho() {
    const Token& tok = expect(TokenType::Echo, "Se esperaba 'echo'");
    std::vector<ExprPtr> args;
    args.push_back(parseExpression());
    while (match(TokenType::Comma)) {
        args.push_back(parseExpression());
    }
    expect(TokenType::Semicolon, "Se esperaba ';' al final de 'echo'");
    return std::make_unique<EchoStmt>(std::move(args), tok.line, tok.col);
}

StmtPtr Parser::parseIf() {
    const Token& tok = expect(TokenType::If, "Se esperaba 'if'");
    expect(TokenType::LParen, "Se esperaba '(' despues de 'if'");
    ExprPtr cond = parseExpression();
    expect(TokenType::RParen, "Se esperaba ')' despues de la condicion");
    StmtPtr thenBranch = parseStatement();

    StmtPtr elseBranch;
    if (check(TokenType::ElseIf)) {
        const Token& elifTok = advance();
        expect(TokenType::LParen, "Se esperaba '(' despues de 'elseif'");
        ExprPtr elifCond = parseExpression();
        expect(TokenType::RParen, "Se esperaba ')' despues de la condicion de 'elseif'");
        StmtPtr elifThen = parseStatement();
        // Rebuild chained elseif/else using recursive tail helper via inline loop
        std::vector<std::tuple<ExprPtr, StmtPtr, int, int>> chain;
        chain.emplace_back(std::move(elifCond), std::move(elifThen), elifTok.line, elifTok.col);
        while (check(TokenType::ElseIf)) {
            const Token& nextElif = advance();
            expect(TokenType::LParen, "Se esperaba '(' despues de 'elseif'");
            ExprPtr c = parseExpression();
            expect(TokenType::RParen, "Se esperaba ')' despues de la condicion de 'elseif'");
            StmtPtr t = parseStatement();
            chain.emplace_back(std::move(c), std::move(t), nextElif.line, nextElif.col);
        }
        StmtPtr tail;
        if (match(TokenType::Else)) {
            tail = parseStatement();
        }
        for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
            tail = std::make_unique<IfStmt>(std::move(std::get<0>(*it)),
                                            std::move(std::get<1>(*it)),
                                            std::move(tail),
                                            std::get<2>(*it),
                                            std::get<3>(*it));
        }
        elseBranch = std::move(tail);
    } else if (match(TokenType::Else)) {
        elseBranch = parseStatement();
    }

    return std::make_unique<IfStmt>(std::move(cond), std::move(thenBranch), std::move(elseBranch),
                                    tok.line, tok.col);
}

StmtPtr Parser::parseWhile() {
    const Token& tok = expect(TokenType::While, "Se esperaba 'while'");
    expect(TokenType::LParen, "Se esperaba '(' despues de 'while'");
    ExprPtr cond = parseExpression();
    expect(TokenType::RParen, "Se esperaba ')' despues de la condicion");
    StmtPtr body = parseStatement();
    return std::make_unique<WhileStmt>(std::move(cond), std::move(body), tok.line, tok.col);
}

StmtPtr Parser::parseDoWhile() {
    const Token& tok = expect(TokenType::Do, "Se esperaba 'do'");
    StmtPtr body = parseStatement();
    expect(TokenType::While, "Se esperaba 'while' despues del bloque 'do'");
    expect(TokenType::LParen, "Se esperaba '(' despues de 'while'");
    ExprPtr cond = parseExpression();
    expect(TokenType::RParen, "Se esperaba ')' despues de la condicion");
    expect(TokenType::Semicolon, "Se esperaba ';' despues de 'do { ... } while (...)'");
    return std::make_unique<DoWhileStmt>(std::move(body), std::move(cond), tok.line, tok.col);
}

StmtPtr Parser::parseFor() {
    const Token& tok = expect(TokenType::For, "Se esperaba 'for'");
    expect(TokenType::LParen, "Se esperaba '(' despues de 'for'");

    ExprPtr init;
    if (!check(TokenType::Semicolon)) {
        init = parseExpression();
    }
    expect(TokenType::Semicolon, "Se esperaba ';' despues de la inicializacion de 'for'");

    ExprPtr cond;
    if (!check(TokenType::Semicolon)) {
        cond = parseExpression();
    }
    expect(TokenType::Semicolon, "Se esperaba ';' despues de la condicion de 'for'");

    ExprPtr update;
    if (!check(TokenType::RParen)) {
        update = parseExpression();
    }
    expect(TokenType::RParen, "Se esperaba ')' despues de las clausulas de 'for'");

    StmtPtr body = parseStatement();
    return std::make_unique<ForStmt>(std::move(init), std::move(cond), std::move(update),
                                     std::move(body), tok.line, tok.col);
}

StmtPtr Parser::parseReturn() {
    const Token& tok = expect(TokenType::Return, "Se esperaba 'return'");
    ExprPtr val;
    if (!check(TokenType::Semicolon)) {
        val = parseExpression();
    }
    expect(TokenType::Semicolon, "Se esperaba ';' despues de 'return'");
    return std::make_unique<ReturnStmt>(std::move(val), tok.line, tok.col);
}

ExprPtr Parser::parseExpression() {
    return parseAssignment();
}

ExprPtr Parser::parseAssignment() {
    if (check(TokenType::Variable)) {
        TokenType next = peekNext().type;
        if (next == TokenType::Equal || next == TokenType::PlusEqual ||
            next == TokenType::MinusEqual || next == TokenType::StarEqual ||
            next == TokenType::SlashEqual || next == TokenType::PercentEqual ||
            next == TokenType::DotEqual) {
            const Token& varTok = advance();
            const Token& opTok = advance();
            ExprPtr val = parseAssignment();
            return std::make_unique<AssignExpr>(varTok.lexeme, opTok.lexeme, std::move(val),
                                                varTok.line, varTok.col);
        }
    }
    return parseOr();
}

ExprPtr Parser::parseOr() {
    ExprPtr left = parseAnd();
    while (check(TokenType::OrOr)) {
        const Token& op = advance();
        ExprPtr right = parseAnd();
        left = std::make_unique<BinaryExpr>(op.lexeme, std::move(left), std::move(right), op.line, op.col);
    }
    return left;
}

ExprPtr Parser::parseAnd() {
    ExprPtr left = parseEquality();
    while (check(TokenType::AndAnd)) {
        const Token& op = advance();
        ExprPtr right = parseEquality();
        left = std::make_unique<BinaryExpr>(op.lexeme, std::move(left), std::move(right), op.line, op.col);
    }
    return left;
}

ExprPtr Parser::parseEquality() {
    ExprPtr left = parseComparison();
    while (check(TokenType::EqualEqual) || check(TokenType::BangEqual) ||
           check(TokenType::EqualEqualEqual) || check(TokenType::BangEqualEqual)) {
        const Token& op = advance();
        ExprPtr right = parseComparison();
        left = std::make_unique<BinaryExpr>(op.lexeme, std::move(left), std::move(right), op.line, op.col);
    }
    return left;
}

ExprPtr Parser::parseComparison() {
    ExprPtr left = parseAdditive();
    while (check(TokenType::Less) || check(TokenType::LessEqual) ||
           check(TokenType::Greater) || check(TokenType::GreaterEqual)) {
        const Token& op = advance();
        ExprPtr right = parseAdditive();
        left = std::make_unique<BinaryExpr>(op.lexeme, std::move(left), std::move(right), op.line, op.col);
    }
    return left;
}

ExprPtr Parser::parseAdditive() {
    ExprPtr left = parseMultiplicative();
    while (check(TokenType::Plus) || check(TokenType::Minus) || check(TokenType::Dot)) {
        const Token& op = advance();
        ExprPtr right = parseMultiplicative();
        left = std::make_unique<BinaryExpr>(op.lexeme, std::move(left), std::move(right), op.line, op.col);
    }
    return left;
}

ExprPtr Parser::parseMultiplicative() {
    ExprPtr left = parseUnary();
    while (check(TokenType::Star) || check(TokenType::Slash) || check(TokenType::Percent)) {
        const Token& op = advance();
        ExprPtr right = parseUnary();
        left = std::make_unique<BinaryExpr>(op.lexeme, std::move(left), std::move(right), op.line, op.col);
    }
    return left;
}

ExprPtr Parser::parseUnary() {
    if (check(TokenType::Minus) || check(TokenType::Plus) || check(TokenType::Bang)) {
        const Token& op = advance();
        ExprPtr operand = parseUnary();
        return std::make_unique<UnaryExpr>(op.lexeme, std::move(operand), op.line, op.col);
    }
    if (check(TokenType::PlusPlus) || check(TokenType::MinusMinus)) {
        const Token& op = advance();
        const Token& varTok = expect(TokenType::Variable, "Se esperaba una variable despues de '" + op.lexeme + "'");
        return std::make_unique<UpdateExpr>(op.lexeme, varTok.lexeme, true, op.line, op.col);
    }
    return parsePostfix();
}

ExprPtr Parser::parsePostfix() {
    if (check(TokenType::Variable) &&
        (peekNext().type == TokenType::PlusPlus || peekNext().type == TokenType::MinusMinus)) {
        const Token& varTok = advance();
        const Token& op = advance();
        return std::make_unique<UpdateExpr>(op.lexeme, varTok.lexeme, false, varTok.line, varTok.col);
    }
    return parsePrimary();
}

ExprPtr Parser::parsePrimary() {
    if (check(TokenType::IntLiteral)) {
        const Token& tok = advance();
        long long val = std::stoll(tok.lexeme);
        return std::make_unique<LiteralExpr>(ValueType::Int, val, tok.line, tok.col);
    }
    if (check(TokenType::FloatLiteral)) {
        const Token& tok = advance();
        double val = std::stod(tok.lexeme);
        return std::make_unique<LiteralExpr>(ValueType::Double, val, tok.line, tok.col);
    }
    if (check(TokenType::StringLiteral)) {
        const Token& tok = advance();
        return std::make_unique<LiteralExpr>(ValueType::String, tok.lexeme, tok.line, tok.col);
    }
    if (check(TokenType::True)) {
        const Token& tok = advance();
        return std::make_unique<LiteralExpr>(ValueType::Bool, true, tok.line, tok.col);
    }
    if (check(TokenType::False)) {
        const Token& tok = advance();
        return std::make_unique<LiteralExpr>(ValueType::Bool, false, tok.line, tok.col);
    }
    if (check(TokenType::PhpEol)) {
        const Token& tok = advance();
        return std::make_unique<LiteralExpr>(ValueType::String, std::string("\n"), tok.line, tok.col, true);
    }
    if (check(TokenType::Variable)) {
        const Token& tok = advance();
        return std::make_unique<VarExpr>(tok.lexeme, tok.line, tok.col);
    }
    if (check(TokenType::Identifier)) {
        const Token& tok = advance();
        if (match(TokenType::LParen)) {
            std::vector<ExprPtr> args;
            if (!check(TokenType::RParen)) {
                do {
                    args.push_back(parseExpression());
                } while (match(TokenType::Comma));
            }
            expect(TokenType::RParen, "Se esperaba ')' despues de los argumentos de '" + tok.lexeme + "'");
            return std::make_unique<CallExpr>(tok.lexeme, std::move(args), tok.line, tok.col);
        }
        throw ParseError("Identificador inesperado '" + tok.lexeme +
                             "' (las variables en PHP empiezan con '$')",
                         tok.line, tok.col);
    }
    if (match(TokenType::LParen)) {
        ExprPtr inner = parseExpression();
        expect(TokenType::RParen, "Se esperaba ')' para cerrar la expresion agrupada");
        return inner;
    }

    const Token& tok = peek();
    throw ParseError("Se esperaba una expresion valida (encontrado: '" +
                         (tok.lexeme.empty() ? tokenTypeName(tok.type) : tok.lexeme) + "')",
                     tok.line, tok.col);
}

} // namespace php2cpp
