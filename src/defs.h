#pragma once

#include <string.h>
#include <string>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>

// Maximum size of a source module, in characters.
#define MAX_TEXT 100000
// Maximum length of a single lexeme, including the terminating zero.
#define MAX_LEX 100
// Number of entries in the keyword table.
#define MAX_KEYW 10

// Maximum identifier length.
#define MAX_IDENT 30
// Maximum length of a numeric constant.
#define MAX_CONST 30
// Maximum comment length.
#define MAX_COMMENT 150

typedef char LEX[MAX_LEX];
typedef char TypeMod[MAX_TEXT];

// Token codes returned by the scanner.
enum LEX_TYPE {
    KW_INT      = 1,
    KW_FLOAT    = 2,
    KW_BOOL     = 3,
    KW_VOID     = 4,
    KW_CLASS    = 5,
    KW_PUBLIC   = 6,
    KW_PRIVATE  = 7,
    KW_IF       = 8,
    KW_ELSE     = 9,
    KW_MAIN     = 10,

    IDENT       = 20,

    DEC_CONST   = 30,
    REAL_CONST  = 31,
    BOOL_CONST  = 32,

    SEMI        = 40,
    COMMA       = 41,
    LPAREN      = 42,
    RPAREN      = 43,
    LBRACE      = 44,
    RBRACE      = 45,
    COLON       = 46,
    DOT         = 47,
    TILDE       = 48,

    EQ          = 50,
    NEQ         = 51,
    LE          = 52,
    GE          = 53,
    LT          = 54,
    GT          = 55,
    ASSIGN      = 56,
    PLUS        = 57,
    MINUS       = 58,
    MULT        = 59,
    DIV         = 60,
    MOD         = 61,
    AND         = 62,
    OR          = 63,
    NOT         = 64,

    T_END       = 100
};

// Base compiler exception: message text, source location and error kind.
class TError {
public:
    std::string message;   // human-readable description
    int         line;      // source line, 0 if not applicable
    int         col;       // column within the line, 0 if not applicable

    TError(const std::string & m, int l, int c = 0)
        : message(m), line(l), col(c) {}
    virtual ~TError() {}

    // Name of the error kind, used when printing diagnostics.
    virtual const char * Kind() const { return "Error"; }
};

// Lexical error: invalid character, overlong lexeme or unterminated comment.
class TLexError : public TError {
public:
    TLexError(const std::string & m, int l, int c = 0) : TError(m, l, c) {}
    const char * Kind() const { return "Lexical error"; }
};

// Syntax error: the input does not match the grammar.
class TSynError : public TError {
public:
    TSynError(const std::string & m, int l, int c = 0) : TError(m, l, c) {}
    const char * Kind() const { return "Syntax error"; }
};

// Semantic error: a context condition of the language is violated.
class TSemError : public TError {
public:
    TSemError(const std::string & m, int l, int c = 0) : TError(m, l, c) {}
    const char * Kind() const { return "Semantic error"; }
};

// Runtime error: division by zero, uninitialized variable, unsupported construct.
class TRunError : public TError {
public:
    TRunError(const std::string & m, int l, int c = 0) : TError(m, l, c) {}
    const char * Kind() const { return "Runtime error"; }
};
