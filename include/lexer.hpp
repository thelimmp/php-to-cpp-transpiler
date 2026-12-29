#pragma once

#include "token.hpp"

#include <stdexcept>
#include <string>
#include <vector>

namespace php2cpp {

class LexerError : public std::runtime_error {
public:
    int line;
    int col;
    LexerError(const std::string& msg, int line_, int col_)
        : std::runtime_error("Error lexico [" + std::to_string(line_) + ":" +
                             std::to_string(col_) + "]: " + msg),
          line(line_),
          col(col_) {}
};

class Lexer {
public:
    explicit Lexer(std::string source);
    std::vector<Token> tokenize();

private:
    std::string src_;
    size_t pos_ = 0;
    int line_ = 1;
    int col_ = 1;

    bool isAtEnd() const;
    char peek() const;
    char peekNext() const;
    char peekAt(size_t offset) const;
    char advance();
    bool match(char expected);

    void skipWhitespaceAndComments();
    Token readVariable();
    Token readIdentifierOrKeyword();
    Token readNumber(bool startsWithDot = false);
    Token readString(char quote);
};

} // namespace php2cpp
