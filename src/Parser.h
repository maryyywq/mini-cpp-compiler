#pragma once

#include "defs.h"
#include "Scanner.h"
#include "SemTree.h"
#include "Interp.h"

// Static type of an expression, with the class entry for object types.
struct TypeInfo {
    DATA_TYPE type;
    SemNode * cls;
    bool      fromComparison;  // result of a comparison (bool that may be used as a number)

    TypeInfo(DATA_TYPE t = TYPE_VOID, SemNode * c = NULL, bool fc = false)
        : type(t), cls(c), fromComparison(fc) {}
};

// Result of parsing an lvalue: `name` or `name.field.field...`.
struct LValueInfo {
    TypeInfo    t;           // static type of the lvalue
    SemNode   * obj;         // entry of the variable or of the last field in the chain
    TObject   * robj;        // object that stores the field (NULL for a plain variable)
    TObject   * receiver;    // object the lvalue refers to (used for method calls)
    bool        assignable;  // whether the lvalue may appear left of '='
    bool        simple;      // plain variable without field access
    std::string path;        // full path for trace output, e.g. "p.x"
    int         line, col;   // position of the lvalue

    LValueInfo() : obj(NULL), robj(NULL), receiver(NULL),
                   assignable(false), simple(true), line(0), col(0) {}
};

// Recursive-descent parser. Depending on the flags it performs syntax analysis only,
// syntax + semantic analysis, or also interprets the program while parsing it.
class TParser {
public:
    TParser(TScanner * s, bool semantics = true, bool interpret = false,
            bool treeTrace = false);
    ~TParser();

    // 1) Program: the grammar's start symbol, parsed until end of file.
    void Program();

    // Root of the semantic tree (the global scope).
    Tree * SemTreeRoot() { return root; }

private:
    TScanner * sc;          // token source
    Tree     * root;        // root of the semantic tree (global scope)
    bool       semOn;       // perform semantic checks
    bool       interpOn;    // interpret the program
    bool       treeTrace;   // print the tree when entering and leaving blocks
    bool       exec;        // whether the fragment being parsed is executed
    const char * scope;     // current scope label for trace output: global, main or object
    Value      lastValue;   // value of the last parsed expression
    TObject  * curObj;      // object whose method is being executed (NULL outside methods)
    std::string fileName;   // source file, re-opened to execute method bodies
    bool       memberPrivate; // current access mode inside a class body
    int        t;           // current token code
    LEX        lex;         // current token text

    // Token handling.
    void next();
    int  lookAhead(int k);
    void match(int expected, const char * what);
    [[noreturn]] void error(const char * msg);

    bool isTypeStart() const;
    bool isVarDeclStart();
    bool running() const { return interpOn && exec; }
    void traceTree(const char * what, int line);

    // Grammar rules (semantic actions and interpretation are embedded in them).
    void TopDecl();          // 2) top-level declaration
    void ClassDecl();        // 3) class
    void ClassMemberList(SemNode * clsRec, const std::string & clsName);  // 4)
    void ClassMember(SemNode * clsRec, const std::string & clsName);      // 5)
    enum MethodKind { METHOD, CONSTRUCTOR, DESTRUCTOR };
    void MethodDecl(SemNode * clsRec, const std::string & clsName,
                    MethodKind kind);
    void AccessSpec();       // 6) access specifier
    void VarDecl(bool classMember = false); // 7) variable declaration
    TypeInfo Type();         // 8) type
    void MainFunc();         // 9) main function
    void Block();            // 10) block
    void Stmt();             // 11) statement
    void StmtTail(const LValueInfo & lv); // 12) assignment or method call tail
    void CallOwnMethod();    // call of a method of the current object: IDENT ( ) ;
    void ElseOpt();          // 13) optional else branch
    LValueInfo LValue();     // 14) lvalue
    TypeInfo Expr();         // 15) ||
    TypeInfo AndExpr();      // 16) &&
    TypeInfo RelExpr();      // 17) < <= > >=
    TypeInfo EqExpr();       // 18) == !=
    TypeInfo AddExpr();      // 19) + -
    TypeInfo MulExpr();      // 20) * / %
    TypeInfo UnaryExpr();    // 21) unary + - !
    TypeInfo Primary();      // 22) primary expression
    TypeInfo Constant();     // 23) constant

    void IdInitList(const TypeInfo & ti, bool classMember);
    void IdInit(const TypeInfo & ti, bool classMember);

    // Objects at runtime.
    TObject * CreateObject(SemNode * cls, int line, int col,
                           const std::string & name);
    void      DestroyObject(TObject * obj);
    void      CopyObject(TObject * dst, TObject * src, int line, int col);
    void      DestroyScopeObjects(Tree * scope);
    void      RunMethod(SemNode * m, TObject * obj, int line, int col);
    SemNode * FindClassMember(SemNode * cls, const std::string & name,
                              DATA_TYPE type);
    SemNode * FindCtor(SemNode * cls);
    SemNode * FindDtor(SemNode * cls);

    // Type checking helpers.
    TypeInfo BinaryNum(const TypeInfo & a, const TypeInfo & b,
                       int line, int col, const std::string & op);
    TypeInfo BinaryBool(const TypeInfo & a, const TypeInfo & b,
                        int line, int col, const std::string & op);
    void CheckAssign(const TypeInfo & dst, const TypeInfo & src,
                     int line, int col, const std::string & ctx);
    std::string TypeStr(const TypeInfo & ti);
};

// Human-readable token name for error messages.
const char * TokenName(int type);
