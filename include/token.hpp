#pragma once

#include <string>

namespace php2cpp {

enum class TokenType {
    // Tags
    PhpOpen,
    PhpClose,

    // Keywords
    Echo,
    If,
    ElseIf,
    Else,
    While,
    Do,
    For,
    Break,
    Continue,
    Function,
    Return,
    True,
    False,
    PhpEol,

    // Type hints
    TypeInt,
    TypeFloat,
    TypeString,
    TypeBool,
    TypeVoid,

    // Identifiers / Literals
    Variable,
    Identifier,
    IntLiteral,
    FloatLiteral,
    StringLiteral,

    // Operators
    Plus,
    Minus,
    Star,
    Slash,
    Percent,
    Dot,
    Bang,
    PlusPlus,
    MinusMinus,
    Equal,
    PlusEqual,
    MinusEqual,
    StarEqual,
    SlashEqual,
    PercentEqual,
    DotEqual,
    EqualEqual,
    EqualEqualEqual,
    BangEqual,
    BangEqualEqual,
    Less,
    LessEqual,
    Greater,
    GreaterEqual,
    AndAnd,
    OrOr,

    // Punctuation
    LParen,
    RParen,
    LBrace,
    RBrace,
    Semicolon,
    Comma,
    Colon,

    Eof
};

struct Token {
    TokenType type;
    std::string lexeme;
    int line;
    int col;
};

std::string tokenTypeName(TokenType type);

} // namespace php2cpp
