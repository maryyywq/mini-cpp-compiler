#pragma once

#include "defs.h"

// Lexical analyzer: reads a source module and produces tokens one by one.
class TScanner {
private:
    TypeMod     text;     // whole source module text
    std::string fileName; // source file name (needed to re-parse method bodies)
    int         pos;      // current position in the text
    int         line;     // current line number
    int         tokPos;   // start position of the last scanned token
    int         tokLine;  // line of the last scanned token

    // Read the source module into the text buffer.
    void getData(const char * FileName);

public:
    explicit TScanner(const char * FileName);

    // Current position and line; used to rewind the scanner or jump into a method body.
    void setPos(int i)  { pos = i; }
    int  getPos() const { return pos; }
    void setLine(int i) { line = i; }
    int  getLine() const { return line; }

    // Start of the current token; used for error locations and look-ahead.
    int  getTokPos() const  { return tokPos; }
    int  getTokLine() const { return tokLine; }
    int  getCol() const     { return ColOf(tokPos); }
    void setTokPos(int i)   { tokPos  = i; }
    void setTokLine(int i)  { tokLine = i; }

    const char * GetFileName() const { return fileName.c_str(); }

    // 1-based column of the character at index `at`.
    int ColOf(int at) const;

    // Throw a lexical error at the current token; never returns.
    [[noreturn]] void printError(const char * err, const char * lex);

    // Scan the next token: return its code and store its text in `l`.
    int Scanner(LEX l);
};
