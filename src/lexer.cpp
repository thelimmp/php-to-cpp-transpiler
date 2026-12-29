#include "lexer.hpp"

#include <cctype>
#include <unordered_map>

namespace php2cpp {

std::string tokenTypeName(TokenType type) {
    switch (type) {
        case TokenType::PhpOpen: return "PHP_OPEN";
        case TokenType::PhpClose: return "PHP_CLOSE";
        case TokenType::Echo: return "ECHO";
        case TokenType::If: return "IF";
        case TokenType::ElseIf: return "ELSEIF";
        case TokenType::Else: return "ELSE";
        case TokenType::While: return "WHILE";
        case TokenType::Do: return "DO";
        case TokenType::For: return "FOR";
        case TokenType::Break: return "BREAK";
        case TokenType::Continue: return "CONTINUE";
        case TokenType::Function: return "FUNCTION";
        case TokenType::Return: return "RETURN";
        case TokenType::True: return "TRUE";
        case TokenType::False: return "FALSE";
        case TokenType::PhpEol: return "PHP_EOL";
        case TokenType::TypeInt: return "TYPE_INT";
        case TokenType::TypeFloat: return "TYPE_FLOAT";
        case TokenType::TypeString: return "TYPE_STRING";
        case TokenType::TypeBool: return "TYPE_BOOL";
        case TokenType::TypeVoid: return "TYPE_VOID";
        case TokenType::Variable: return "VARIABLE";
        case TokenType::Identifier: return "IDENTIFIER";
        case TokenType::IntLiteral: return "INT_LITERAL";
        case TokenType::FloatLiteral: return "FLOAT_LITERAL";
        case TokenType::StringLiteral: return "STRING_LITERAL";
        case TokenType::Plus: return "PLUS";
        case TokenType::Minus: return "MINUS";
        case TokenType::Star: return "STAR";
        case TokenType::Slash: return "SLASH";
        case TokenType::Percent: return "PERCENT";
        case TokenType::Dot: return "DOT";
        case TokenType::Bang: return "BANG";
        case TokenType::PlusPlus: return "PLUS_PLUS";
        case TokenType::MinusMinus: return "MINUS_MINUS";
        case TokenType::Equal: return "EQUAL";
        case TokenType::PlusEqual: return "PLUS_EQUAL";
        case TokenType::MinusEqual: return "MINUS_EQUAL";
        case TokenType::StarEqual: return "STAR_EQUAL";
        case TokenType::SlashEqual: return "SLASH_EQUAL";
        case TokenType::PercentEqual: return "PERCENT_EQUAL";
        case TokenType::DotEqual: return "DOT_EQUAL";
        case TokenType::EqualEqual: return "EQUAL_EQUAL";
        case TokenType::EqualEqualEqual: return "STRICT_EQUAL";
        case TokenType::BangEqual: return "BANG_EQUAL";
        case TokenType::BangEqualEqual: return "STRICT_NOT_EQUAL";
        case TokenType::Less: return "LESS";
        case TokenType::LessEqual: return "LESS_EQUAL";
        case TokenType::Greater: return "GREATER";
        case TokenType::GreaterEqual: return "GREATER_EQUAL";
        case TokenType::AndAnd: return "AND_AND";
        case TokenType::OrOr: return "OR_OR";
        case TokenType::LParen: return "LPAREN";
        case TokenType::RParen: return "RPAREN";
        case TokenType::LBrace: return "LBRACE";
        case TokenType::RBrace: return "RBRACE";
        case TokenType::Semicolon: return "SEMICOLON";
        case TokenType::Comma: return "COMMA";
        case TokenType::Colon: return "COLON";
        case TokenType::Eof: return "EOF";
    }
    return "UNKNOWN";
}

Lexer::Lexer(std::string source) : src_(std::move(source)) {}

bool Lexer::isAtEnd() const {
    return pos_ >= src_.size();
}

char Lexer::peek() const {
    return isAtEnd() ? '\0' : src_[pos_];
}

char Lexer::peekNext() const {
    return (pos_ + 1 >= src_.size()) ? '\0' : src_[pos_ + 1];
}

char Lexer::peekAt(size_t offset) const {
    return (pos_ + offset >= src_.size()) ? '\0' : src_[pos_ + offset];
}

char Lexer::advance() {
    char c = src_[pos_++];
    if (c == '\n') {
        line_++;
        col_ = 1;
    } else {
        col_++;
    }
    return c;
}

bool Lexer::match(char expected) {
    if (isAtEnd() || src_[pos_] != expected) return false;
    advance();
    return true;
}

void Lexer::skipWhitespaceAndComments() {
    while (!isAtEnd()) {
        char c = peek();
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            advance();
        } else if (c == '/' && peekNext() == '/') {
            while (!isAtEnd() && peek() != '\n') {
                advance();
            }
        } else if (c == '#') {
            while (!isAtEnd() && peek() != '\n') {
                advance();
            }
        } else if (c == '/' && peekNext() == '*') {
            int startLine = line_;
            int startCol = col_;
            advance(); // '/'
            advance(); // '*'
            bool closed = false;
            while (!isAtEnd()) {
                if (peek() == '*' && peekNext() == '/') {
                    advance();
                    advance();
                    closed = true;
                    break;
                }
                advance();
            }
            if (!closed) {
                throw LexerError("Comentario de bloque /* sin cerrar", startLine, startCol);
            }
        } else {
            break;
        }
    }
}

Token Lexer::readVariable() {
    int startLine = line_;
    int startCol = col_;
    advance(); // '$'
    if (isAtEnd()) {
        throw LexerError("Se esperaba un nombre de variable despues de '$'", startLine, startCol);
    }
    char first = peek();
    if (!std::isalpha(static_cast<unsigned char>(first)) && first != '_') {
        throw LexerError(std::string("Nombre de variable invalido despues de '$': '") + first + "'",
                         line_, col_);
    }
    std::string name;
    while (!isAtEnd()) {
        char c = peek();
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') {
            name.push_back(advance());
        } else {
            break;
        }
    }
    return {TokenType::Variable, name, startLine, startCol};
}

Token Lexer::readIdentifierOrKeyword() {
    int startLine = line_;
    int startCol = col_;
    std::string text;
    while (!isAtEnd()) {
        char c = peek();
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') {
            text.push_back(advance());
        } else {
            break;
        }
    }

    std::string lower;
    lower.reserve(text.size());
    for (char c : text) {
        lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (lower == "true") return {TokenType::True, text, startLine, startCol};
    if (lower == "false") return {TokenType::False, text, startLine, startCol};

    static const std::unordered_map<std::string, TokenType> kKeywords = {
        {"echo", TokenType::Echo},
        {"if", TokenType::If},
        {"elseif", TokenType::ElseIf},
        {"else", TokenType::Else},
        {"while", TokenType::While},
        {"do", TokenType::Do},
        {"for", TokenType::For},
        {"break", TokenType::Break},
        {"continue", TokenType::Continue},
        {"function", TokenType::Function},
        {"return", TokenType::Return},
        {"PHP_EOL", TokenType::PhpEol},
        {"int", TokenType::TypeInt},
        {"float", TokenType::TypeFloat},
        {"string", TokenType::TypeString},
        {"bool", TokenType::TypeBool},
        {"void", TokenType::TypeVoid},
    };
    auto it = kKeywords.find(text);
    if (it != kKeywords.end()) {
        return {it->second, text, startLine, startCol};
    }
    return {TokenType::Identifier, text, startLine, startCol};
}

Token Lexer::readNumber(bool startsWithDot) {
    int startLine = line_;
    int startCol = col_;
    std::string text;
    bool isFloat = startsWithDot;

    if (startsWithDot) {
        text.push_back(advance()); // '.'
    }

    while (!isAtEnd() && std::isdigit(static_cast<unsigned char>(peek()))) {
        text.push_back(advance());
    }

    if (!isFloat && peek() == '.' && std::isdigit(static_cast<unsigned char>(peekNext()))) {
        isFloat = true;
        text.push_back(advance()); // '.'
        while (!isAtEnd() && std::isdigit(static_cast<unsigned char>(peek()))) {
            text.push_back(advance());
        }
    }

    return {isFloat ? TokenType::FloatLiteral : TokenType::IntLiteral, text, startLine, startCol};
}

Token Lexer::readString(char quote) {
    int startLine = line_;
    int startCol = col_;
    advance(); // opening quote
    std::string out;
    while (!isAtEnd() && peek() != quote) {
        char c = advance();
        if (c == '\\') {
            if (isAtEnd()) {
                throw LexerError("Secuencia de escape incompleta al final del archivo", line_, col_);
            }
            char esc = advance();
            if (quote == '"') {
                switch (esc) {
                    case 'n': out.push_back('\n'); break;
                    case 't': out.push_back('\t'); break;
                    case 'r': out.push_back('\r'); break;
                    case '\\': out.push_back('\\'); break;
                    case '"': out.push_back('"'); break;
                    case '$': out.push_back('$'); break;
                    default:
                        out.push_back('\\');
                        out.push_back(esc);
                        break;
                }
            } else {
                // Single-quoted PHP string only escapes \\ and \'
                if (esc == '\\' || esc == '\'') {
                    out.push_back(esc);
                } else {
                    out.push_back('\\');
                    out.push_back(esc);
                }
            }
        } else {
            out.push_back(c);
        }
    }
    if (isAtEnd()) {
        throw LexerError("Cadena de texto sin cerrar", startLine, startCol);
    }
    advance(); // closing quote
    return {TokenType::StringLiteral, out, startLine, startCol};
}

std::vector<Token> Lexer::tokenize() {
    std::vector<Token> tokens;

    while (true) {
        skipWhitespaceAndComments();
        if (isAtEnd()) break;

        int startLine = line_;
        int startCol = col_;
        char c = peek();

        // PHP open tag: <?php
        if (c == '<' && peekAt(1) == '?' &&
            std::tolower(static_cast<unsigned char>(peekAt(2))) == 'p' &&
            std::tolower(static_cast<unsigned char>(peekAt(3))) == 'h' &&
            std::tolower(static_cast<unsigned char>(peekAt(4))) == 'p' &&
            !std::isalnum(static_cast<unsigned char>(peekAt(5))) &&
            peekAt(5) != '_') {
            for (int i = 0; i < 5; ++i) advance();
            tokens.push_back({TokenType::PhpOpen, "<?php", startLine, startCol});
            continue;
        }

        // PHP close tag: ?>
        if (c == '?' && peekNext() == '>') {
            advance();
            advance();
            tokens.push_back({TokenType::PhpClose, "?>", startLine, startCol});
            continue;
        }

        if (c == '$') {
            tokens.push_back(readVariable());
            continue;
        }

        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            tokens.push_back(readIdentifierOrKeyword());
            continue;
        }

        if (std::isdigit(static_cast<unsigned char>(c))) {
            tokens.push_back(readNumber(false));
            continue;
        }

        if (c == '.' && std::isdigit(static_cast<unsigned char>(peekNext()))) {
            tokens.push_back(readNumber(true));
            continue;
        }

        if (c == '"' || c == '\'') {
            tokens.push_back(readString(c));
            continue;
        }

        advance();
        switch (c) {
            case '+':
                if (match('+')) tokens.push_back({TokenType::PlusPlus, "++", startLine, startCol});
                else if (match('=')) tokens.push_back({TokenType::PlusEqual, "+=", startLine, startCol});
                else tokens.push_back({TokenType::Plus, "+", startLine, startCol});
                break;
            case '-':
                if (match('-')) tokens.push_back({TokenType::MinusMinus, "--", startLine, startCol});
                else if (match('=')) tokens.push_back({TokenType::MinusEqual, "-=", startLine, startCol});
                else tokens.push_back({TokenType::Minus, "-", startLine, startCol});
                break;
            case '*':
                if (match('=')) tokens.push_back({TokenType::StarEqual, "*=", startLine, startCol});
                else tokens.push_back({TokenType::Star, "*", startLine, startCol});
                break;
            case '/':
                if (match('=')) tokens.push_back({TokenType::SlashEqual, "/=", startLine, startCol});
                else tokens.push_back({TokenType::Slash, "/", startLine, startCol});
                break;
            case '%':
                if (match('=')) tokens.push_back({TokenType::PercentEqual, "%=", startLine, startCol});
                else tokens.push_back({TokenType::Percent, "%", startLine, startCol});
                break;
            case '.':
                if (match('=')) tokens.push_back({TokenType::DotEqual, ".=", startLine, startCol});
                else tokens.push_back({TokenType::Dot, ".", startLine, startCol});
                break;
            case '=':
                if (match('=')) {
                    if (match('=')) tokens.push_back({TokenType::EqualEqualEqual, "===", startLine, startCol});
                    else tokens.push_back({TokenType::EqualEqual, "==", startLine, startCol});
                } else {
                    tokens.push_back({TokenType::Equal, "=", startLine, startCol});
                }
                break;
            case '!':
                if (match('=')) {
                    if (match('=')) tokens.push_back({TokenType::BangEqualEqual, "!==", startLine, startCol});
                    else tokens.push_back({TokenType::BangEqual, "!=", startLine, startCol});
                } else {
                    tokens.push_back({TokenType::Bang, "!", startLine, startCol});
                }
                break;
            case '<':
                if (match('=')) tokens.push_back({TokenType::LessEqual, "<=", startLine, startCol});
                else tokens.push_back({TokenType::Less, "<", startLine, startCol});
                break;
            case '>':
                if (match('=')) tokens.push_back({TokenType::GreaterEqual, ">=", startLine, startCol});
                else tokens.push_back({TokenType::Greater, ">", startLine, startCol});
                break;
            case '&':
                if (match('&')) tokens.push_back({TokenType::AndAnd, "&&", startLine, startCol});
                else throw LexerError("Operador '&' no soportado (use '&&')", startLine, startCol);
                break;
            case '|':
                if (match('|')) tokens.push_back({TokenType::OrOr, "||", startLine, startCol});
                else throw LexerError("Operador '|' no soportado (use '||')", startLine, startCol);
                break;
            case '(': tokens.push_back({TokenType::LParen, "(", startLine, startCol}); break;
            case ')': tokens.push_back({TokenType::RParen, ")", startLine, startCol}); break;
            case '{': tokens.push_back({TokenType::LBrace, "{", startLine, startCol}); break;
            case '}': tokens.push_back({TokenType::RBrace, "}", startLine, startCol}); break;
            case ';': tokens.push_back({TokenType::Semicolon, ";", startLine, startCol}); break;
            case ',': tokens.push_back({TokenType::Comma, ",", startLine, startCol}); break;
            case ':': tokens.push_back({TokenType::Colon, ":", startLine, startCol}); break;
            default:
                throw LexerError(std::string("Caracter no reconocido: '") + c + "'", startLine, startCol);
        }
    }

    tokens.push_back({TokenType::Eof, "", line_, col_});
    return tokens;
}

} // namespace php2cpp
