#include "Scanner.h"

// Keyword table and the matching token codes.
static const char * const Keywords[MAX_KEYW] = {
    "int", "float", "bool", "void", "class",
    "public", "private", "if", "else", "main"
};

static const int KeywordTypes[MAX_KEYW] = {
    KW_INT, KW_FLOAT, KW_BOOL, KW_VOID, KW_CLASS,
    KW_PUBLIC, KW_PRIVATE, KW_IF, KW_ELSE, KW_MAIN
};

// Load the source text and place the cursor at its beginning.
TScanner::TScanner(const char * FileName)
    : fileName(FileName), pos(0), line(1), tokPos(0), tokLine(1) {
    getData(FileName);
}

// Column is counted from the previous line break.
int TScanner::ColOf(int at) const {
    int i = at;
    while (i > 0 && text[i - 1] != '\n')
        i--;
    return at - i + 1;
}

void TScanner::printError(const char * err, const char * lex) {
    std::string msg = err;
    if (lex != NULL && lex[0] != '\0')
        msg += std::string(". Fragment: \"") + lex + "\"";
    throw TLexError(msg, tokLine, ColOf(tokPos));
}

// Read the whole file into `text` and terminate it with '\0'.
void TScanner::getData(const char * FileName) {
    FILE * in = fopen(FileName, "rb");
    if (in == NULL)
        throw TError(std::string("cannot open input file ") + FileName, 0);

    size_t n = fread(text, 1, MAX_TEXT, in);
    fclose(in);
    if (n >= MAX_TEXT)
        throw TLexError("source module is too large", 0);
    text[n] = '\0';
}

int TScanner::Scanner(LEX l) {
    memset(l, 0, MAX_LEX);
    int i = 0;

    // Remember where the fragment starts so that errors point to it.
    tokPos  = pos;
    tokLine = line;

    // Skip whitespace and comments.
    while (text[pos] != '\0') {
        if (text[pos] == ' ' || text[pos] == '\t' || text[pos] == '\r') {
            pos++;
            continue;
        }
        if (text[pos] == '\n') {
            line++;
            pos++;
            continue;
        }

        // Single-line comment: // ...
        if (text[pos] == '/' && text[pos + 1] == '/') {
            tokPos  = pos;
            tokLine = line;
            pos += 2;
            int len = 0;
            while (text[pos] != '\n' && text[pos] != '\0') {
                if (++len > MAX_COMMENT)
                    printError("comment is too long (max 150 characters)", "");
                pos++;
            }
            continue;
        }

        // Multi-line comment: /* ... */
        if (text[pos] == '/' && text[pos + 1] == '*') {
            tokPos  = pos;
            tokLine = line;
            pos += 2;
            int len = 0;
            while (text[pos] != '\0' &&
                   !(text[pos] == '*' && text[pos + 1] == '/')) {
                if (++len > MAX_COMMENT)
                    printError("comment is too long (max 150 characters)", "");
                if (text[pos] == '\n')
                    line++;
                pos++;
            }
            if (text[pos] == '\0')
                printError("unterminated comment", "");
            pos += 2;
            continue;
        }
        break;
    }

    tokPos  = pos;
    tokLine = line;

    if (text[pos] == '\0')
        return T_END;

    // Identifier, keyword or boolean constant.
    if (isalpha((unsigned char)text[pos]) || text[pos] == '_') {
        while (isalnum((unsigned char)text[pos]) || text[pos] == '_') {
            if (i >= MAX_IDENT)
                printError("identifier is too long (max 30 characters)", l);
            l[i++] = text[pos++];
        }

        for (int j = 0; j < MAX_KEYW; j++)
            if (strcmp(l, Keywords[j]) == 0)
                return KeywordTypes[j];

        if (strcmp(l, "true") == 0 || strcmp(l, "false") == 0)
            return BOOL_CONST;

        return IDENT;
    }

    // Numeric constant: digits, optionally followed by '.' and more digits;
    // a leading '.' is allowed when a digit follows (".5").
    if (isdigit((unsigned char)text[pos]) ||
        (text[pos] == '.' && isdigit((unsigned char)text[pos + 1]))) {
        bool isReal   = false;
        bool seenDot  = false;
        while (isdigit((unsigned char)text[pos]) ||
               (text[pos] == '.' && !seenDot)) {
            if (text[pos] == '.') {
                seenDot = true;
                isReal  = true;
            }
            if (i >= MAX_CONST)
                printError("numeric constant is too long (max 30 characters)", l);
            l[i++] = text[pos++];
        }
        return isReal ? REAL_CONST : DEC_CONST;
    }

    // Operators and punctuation.
    char c = text[pos++];
    l[0] = c;

    // Two-character operators: the second character is optional for
    // `= ! < >` and mandatory for `& |`.
    if (strchr("=!<>&|", c) != NULL && text[pos] == (c == '&' || c == '|' ? c : '=')) {
        l[1] = text[pos++];
        switch (c) {
            case '=': return EQ;
            case '!': return NEQ;
            case '<': return LE;
            case '>': return GE;
            case '&': return AND;
            case '|': return OR;
        }
    }

    switch (c) {
        case ';': return SEMI;
        case ',': return COMMA;
        case '(': return LPAREN;
        case ')': return RPAREN;
        case '{': return LBRACE;
        case '}': return RBRACE;
        case ':': return COLON;
        case '.': return DOT;
        case '~': return TILDE;
        case '+': return PLUS;
        case '-': return MINUS;
        case '*': return MULT;
        case '/': return DIV;
        case '%': return MOD;
        case '=': return ASSIGN;
        case '!': return NOT;
        case '<': return LT;
        case '>': return GT;
        case '&': printError("expected '&' after '&'", l);
        case '|': printError("expected '|' after '|'", l);
        default:  printError("invalid character", l);
    }
}
