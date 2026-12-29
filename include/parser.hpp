#pragma once

#include "ast.hpp"
#include "token.hpp"

#include <stdexcept>
#include <string>
#include <vector>

namespace php2cpp {

class ParseError : public std::runtime_error {
public:
    int line;
    int col;
    ParseError(const std::string& msg, int line_, int col_)
        : std::runtime_error("Error sintactico [" + std::to_string(line_) + ":" +
                             std::to_string(col_) + "]: " + msg),
          line(line_),
          col(col_) {}
};

class Parser {
public:
    explicit Parser(std::vector<Token> tokens);
    Program parse();

private:
    std::vector<Token> tokens_;
    size_t pos_ = 0;

    bool isAtEnd() const;
    const Token& peek() const;
    const Token& peekNext() const;
    const Token& previous() const;
    const Token& advance();
    bool check(TokenType type) const;
    bool match(TokenType type);
    const Token& expect(TokenType type, const std::string& msg);
    bool isTypeHint(TokenType type) const;
    ValueType tokenToValueType(TokenType type) const;

    FunctionDecl parseFunctionDecl();
    StmtPtr parseStatement();
    StmtPtr parseBlock();
    StmtPtr parseEcho();
    StmtPtr parseIf();
    StmtPtr parseWhile();
    StmtPtr parseDoWhile();
    StmtPtr parseFor();
    StmtPtr parseReturn();

    ExprPtr parseExpression();
    ExprPtr parseAssignment();
    ExprPtr parseOr();
    ExprPtr parseAnd();
    ExprPtr parseEquality();
    ExprPtr parseComparison();
    ExprPtr parseAdditive();
    ExprPtr parseMultiplicative();
    ExprPtr parseUnary();
    ExprPtr parsePostfix();
    ExprPtr parsePrimary();
};

} // namespace php2cpp
