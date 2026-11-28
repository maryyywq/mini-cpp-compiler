#include "Parser.h"
#include <vector>

const char * TokenName(int type) {
    switch (type) {
        case KW_INT:     return "int";
        case KW_FLOAT:   return "float";
        case KW_BOOL:    return "bool";
        case KW_VOID:    return "void";
        case KW_CLASS:   return "class";
        case KW_PUBLIC:  return "public";
        case KW_PRIVATE: return "private";
        case KW_IF:      return "if";
        case KW_ELSE:    return "else";
        case KW_MAIN:    return "main";
        case IDENT:      return "identifier";
        case DEC_CONST:  return "integer constant";
        case REAL_CONST: return "real constant";
        case BOOL_CONST: return "boolean constant";
        case SEMI:       return ";";
        case COMMA:      return ",";
        case LPAREN:     return "(";
        case RPAREN:     return ")";
        case LBRACE:     return "{";
        case RBRACE:     return "}";
        case COLON:      return ":";
        case DOT:        return ".";
        case TILDE:      return "~";
        case EQ:         return "==";
        case NEQ:        return "!=";
        case LE:         return "<=";
        case GE:         return ">=";
        case LT:         return "<";
        case GT:         return ">";
        case ASSIGN:     return "=";
        case PLUS:       return "+";
        case MINUS:      return "-";
        case MULT:       return "*";
        case DIV:        return "/";
        case MOD:        return "%";
        case AND:        return "&&";
        case OR:         return "||";
        case NOT:        return "!";
        case T_END:      return "end of file";
        default:         return "unknown token";
    }
}

static bool IsNum(DATA_TYPE t) {
    return t == TYPE_INT || t == TYPE_FLOAT;
}

// Result type of arithmetic without semantic checks: float if any operand is float.
static TypeInfo ArithResult(const TypeInfo & a, const TypeInfo & b) {
    return TypeInfo((a.type == TYPE_FLOAT || b.type == TYPE_FLOAT)
                    ? TYPE_FLOAT : TYPE_INT);
}

TParser::TParser(TScanner * s, bool semantics, bool interpret, bool trace)
    : sc(s), root(NULL), semOn(semantics), interpOn(interpret), treeTrace(trace),
      exec(true), scope("global"), curObj(NULL), fileName(s->GetFileName()),
      memberPrivate(false), t(T_END) {
    root = new Tree(NULL, NULL, NULL, new SemNode("", TYPE_SCOPE, 1, 1));
    if (semOn)
        Tree::Cur = root;
    next();
}

TParser::~TParser() {
    delete root;
}

// ---------------------------------------------------------------------------
// Token handling
// ---------------------------------------------------------------------------

void TParser::next() {
    t = sc->Scanner(lex);
}

// Code of the token k positions ahead; the scanner state is restored afterwards.
int TParser::lookAhead(int k) {
    int savePos  = sc->getPos();
    int saveLine = sc->getLine();
    int saveTok  = sc->getTokPos();
    int saveTokL = sc->getTokLine();

    int type = T_END;
    LEX l;
    for (int i = 0; i < k; i++) {
        type = sc->Scanner(l);
        if (type == T_END)
            break;
    }

    sc->setPos(savePos);
    sc->setLine(saveLine);
    sc->setTokPos(saveTok);
    sc->setTokLine(saveTokL);
    return type;
}

// Require the current token to be `expected` and advance past it.
void TParser::match(int expected, const char * what) {
    if (t != expected)
        error((std::string("expected: ") + what).c_str());
    next();
}

void TParser::error(const char * msg) {
    std::string full = std::string(msg) + ", found: " + TokenName(t);
    if (t != T_END && lex[0] != '\0')
        full += std::string(" \"") + lex + "\"";
    throw TSynError(full, sc->getTokLine(), sc->getCol());
}

std::string TParser::TypeStr(const TypeInfo & ti) {
    if (ti.type == TYPE_OBJECT)
        return std::string("object of class ") + (ti.cls ? ti.cls->id : "?");
    return TypeName(ti.type);
}

bool TParser::isTypeStart() const {
    return t == KW_INT || t == KW_FLOAT || t == KW_BOOL || t == IDENT;
}

// Inside a block a declaration may start with a class name: `A a;` (IDENT IDENT).
bool TParser::isVarDeclStart() {
    if (t == KW_INT || t == KW_FLOAT || t == KW_BOOL)
        return true;
    return t == IDENT && lookAhead(1) == IDENT;
}

// Print the semantic tree in tree-trace mode (-t).
void TParser::traceTree(const char * what, int line) {
    if (!running() || !treeTrace || TInterpreter::out == NULL)
        return;
    fprintf(TInterpreter::out, "%s (line %d):\n", what, line);
    Tree::Cur->PrintTrace(TInterpreter::out);
}

// ---------------------------------------------------------------------------
// Declarations
// ---------------------------------------------------------------------------

// 1) Program -> TopDecl* EOF
void TParser::Program() {
    while (t != T_END)
        TopDecl();

    // Global objects are destroyed (destructors run) when the program ends.
    if (running()) {
        Tree * top = Tree::Cur;
        while (top != NULL && top->Up != NULL)
            top = top->Up;
        DestroyScopeObjects(top);
    }
}

// 2) TopDecl -> ClassDecl | MainFunc | VarDecl
void TParser::TopDecl() {
    if (t == KW_CLASS)
        ClassDecl();
    else if (t == KW_VOID)
        MainFunc();
    else if (isTypeStart())
        VarDecl();
    else
        error("expected a top-level declaration (class, type or void main)");
}

// 3) ClassDecl -> class IDENT { ClassMemberList }
void TParser::ClassDecl() {
    match(KW_CLASS, "class");
    std::string clsName = lex;
    int l = sc->getTokLine();
    int c = sc->getCol();
    match(IDENT, "class name");

    SemNode * clsRec = NULL;
    Tree    * outer  = semOn ? Tree::Cur : NULL;
    memberPrivate    = false;      // members are public by default

    if (semOn) {
        // The class name belongs to the enclosing scope,
        // its members form a scope of their own.
        Tree * clsTree = Tree::Cur->SemInclude(clsName, TYPE_CLASS, l, c);
        clsRec = clsTree->n;
        Tree::Cur = clsTree;
    }

    // A class body is a declaration: nothing inside it is executed here.
    bool savedExec = exec;
    exec = false;
    match(LBRACE, "{");
    ClassMemberList(clsRec, clsName);
    match(RBRACE, "}");
    exec = savedExec;

    if (semOn)
        Tree::Cur = outer;
}

// 4) ClassMemberList -> ClassMember*
void TParser::ClassMemberList(SemNode * clsRec, const std::string & clsName) {
    while (t != RBRACE && t != T_END)
        ClassMember(clsRec, clsName);
}

// 5) ClassMember -> AccessSpec
//                 | void IDENT ( ) Block      (method)
//                 | IDENT ( ) Block           (constructor)
//                 | ~ IDENT ( ) Block         (destructor)
//                 | VarDecl                   (field)
void TParser::ClassMember(SemNode * clsRec, const std::string & clsName) {
    if (t == KW_PUBLIC || t == KW_PRIVATE) {
        AccessSpec();
    }
    else if (t == KW_VOID) {
        next();
        MethodDecl(clsRec, clsName, METHOD);
    }
    else if (t == TILDE) {
        next();
        MethodDecl(clsRec, clsName, DESTRUCTOR);
    }
    else if (t == IDENT && lookAhead(1) == LPAREN) {
        MethodDecl(clsRec, clsName, CONSTRUCTOR);
    }
    else if (isTypeStart()) {
        VarDecl(true);
    }
    else {
        error("expected a class member");
    }
}

// IDENT ( ) Block — the common tail of methods, constructors and destructors.
// The body is parsed (and checked) here but executed only when the method is
// called, so its position is remembered for RunMethod.
void TParser::MethodDecl(SemNode * clsRec, const std::string & clsName,
                         MethodKind kind) {
    static const char * const what[] = {
        "method name", "constructor name", "destructor name"
    };
    std::string name = lex;
    int l = sc->getTokLine();
    int c = sc->getCol();
    match(IDENT, what[kind]);

    Tree * m = NULL;
    if (semOn) {
        if (kind != METHOD && name != clsName)
            throw TSemError(std::string(what[kind]) + " \"" + name +
                            "\" does not match class name \"" + clsName + "\"",
                            l, c);
        m = Tree::Cur->SemInclude(kind == DESTRUCTOR ? "~" + name : name,
                                  TYPE_FUNCT, l, c);
        m->n->ref       = clsRec;
        m->n->isPrivate = memberPrivate;
    }

    match(LPAREN, "(");
    match(RPAREN, ")");
    if (m != NULL) {
        m->n->bodyPos  = sc->getTokPos();
        m->n->bodyLine = sc->getTokLine();
    }
    Block();
}

// 6) AccessSpec -> (public | private) :   — applies to the members that follow.
void TParser::AccessSpec() {
    if (t == KW_PUBLIC)
        memberPrivate = false;
    else if (t == KW_PRIVATE)
        memberPrivate = true;
    else
        error("expected access specifier public or private");
    next();
    match(COLON, ":");
}

// 7) VarDecl -> Type IdInitList ;
void TParser::VarDecl(bool classMember) {
    TypeInfo ti = Type();
    IdInitList(ti, classMember);
    match(SEMI, ";");
}

// 8) Type -> int | float | bool | IDENT
TypeInfo TParser::Type() {
    if (t == KW_INT)   { next(); return TypeInfo(TYPE_INT);   }
    if (t == KW_FLOAT) { next(); return TypeInfo(TYPE_FLOAT); }
    if (t == KW_BOOL)  { next(); return TypeInfo(TYPE_BOOL);  }

    if (t == IDENT) {
        TypeInfo ti(TYPE_OBJECT);
        if (semOn)
            ti.cls = Tree::Cur->SemGetClass(lex, sc->getTokLine(),
                                            sc->getCol())->n;
        next();
        return ti;
    }

    error("expected a type (int, float, bool or class name)");
}

// 9) MainFunc -> void main ( ) Block
void TParser::MainFunc() {
    match(KW_VOID, "void");
    int l = sc->getTokLine();
    int c = sc->getCol();
    match(KW_MAIN, "main");
    if (semOn)
        Tree::Cur->SemInclude("main", TYPE_FUNCT, l, c);
    match(LPAREN, "(");
    match(RPAREN, ")");

    const char * savedScope = scope;
    scope = "main";
    Block();
    scope = savedScope;
}

// IdInitList -> IdInit ( , IdInit )*
void TParser::IdInitList(const TypeInfo & ti, bool classMember) {
    IdInit(ti, classMember);
    while (t == COMMA) {
        next();
        IdInit(ti, classMember);
    }
}

// IdInit -> IDENT ( = Expr )?
void TParser::IdInit(const TypeInfo & ti, bool classMember) {
    std::string name = lex;
    int l = sc->getTokLine();
    int c = sc->getCol();
    match(IDENT, "variable name");

    bool     hasInit = false;
    TypeInfo initType;
    Value    initValue;
    if (t == ASSIGN) {
        next();
        // A field initializer is evaluated right away (even though the class body
        // is not executed): its value becomes the field's default value.
        bool evalField = classMember && interpOn && !exec;
        if (evalField)
            exec = true;
        initType  = Expr();
        initValue = lastValue;
        if (evalField)
            exec = false;
        hasInit = true;
    }

    if (!semOn)
        return;

    // A variable must not hide a visible class name.
    Tree * existing = Tree::Cur->FindUp(Tree::Cur, name);
    if (existing != NULL && existing->n->type == TYPE_CLASS) {
        char buf[512];
        snprintf(buf, sizeof(buf),
                 "identifier \"%s\" is already declared as a class "
                 "(line %d, column %d) and cannot be used as a variable name",
                 name.c_str(), existing->n->line, existing->n->col);
        throw TSemError(buf, l, c);
    }

    // The identifier becomes visible only after its declaration.
    Tree * v = Tree::Cur->SemInclude(name, ti.type, l, c);
    v->n->ref       = ti.cls;
    v->n->isPrivate = classMember && memberPrivate;
    if (hasInit)
        CheckAssign(ti, initType, l, c, "initialization of variable \"" + name + "\"");

    // A field of the class's own type would make objects infinitely nested.
    if (classMember && ti.type == TYPE_OBJECT && ti.cls != NULL &&
        Tree::Cur->EnclosingClass() == ti.cls)
        throw TSemError("class \"" + ti.cls->id + "\" cannot contain a field "
                        "of its own type", l, c);

    // Creating an object requires an accessible constructor.
    if (ti.type == TYPE_OBJECT && ti.cls != NULL) {
        SemNode * ctor = FindCtor(ti.cls);
        if (ctor != NULL && ctor->isPrivate && Tree::Cur->EnclosingClass() != ti.cls)
            throw TSemError("constructor of class \"" + ti.cls->id +
                            "\" is private and not accessible outside the class",
                            l, c);
    }

    if (classMember) {
        if (hasInit && ti.type == TYPE_OBJECT)
            throw TSemError("initializing an object field is not supported", l, c);
        // Remember the initializer value; CreateObject copies it into new objects.
        if (interpOn && hasInit)
            v->n->val = TInterpreter::Convert(initValue, ti.type, l, c);
    }
    else if (running()) {
        if (ti.type == TYPE_OBJECT) {
            TObject * o = CreateObject(ti.cls, l, c, name);
            v->n->val = Value::Object(o);
            if (hasInit) {
                if (initValue.type != TYPE_OBJECT || initValue.obj == NULL)
                    throw TRunError("an object can only be initialized with an "
                                    "object of the same class", l, c);
                CopyObject(o, initValue.obj, l, c);
            }
        }
        else if (hasInit) {
            TInterpreter::Assign(v->n, initValue, l, c, scope);
        }
    }
}

// ---------------------------------------------------------------------------
// Statements
// ---------------------------------------------------------------------------

// 10) Block -> { ( VarDecl | Stmt )* }
void TParser::Block() {
    int l = sc->getTokLine();
    int c = sc->getCol();

    traceTree("Before entering block", l);
    if (semOn)
        Tree::Cur->SemEnterBlock(l, c);
    traceTree("On entering block", l);

    match(LBRACE, "{");
    while (t != RBRACE && t != T_END) {
        if (isVarDeclStart())
            VarDecl();
        else
            Stmt();
    }

    traceTree("Before leaving block", sc->getTokLine());
    match(RBRACE, "}");

    // Objects declared in the block are destroyed when it ends.
    if (running())
        DestroyScopeObjects(Tree::Cur);

    // While interpreting, the block's entries are removed from the tree on exit.
    if (semOn)
        Tree::Cur->SemExitBlock(interpOn);

    traceTree("After leaving block", sc->getTokLine());
}

// 11) Stmt -> ;
//          | Block
//          | if ( Expr ) Stmt ElseOpt
//          | IDENT ( ) ;              (call of a method of the current object)
//          | LValue StmtTail
void TParser::Stmt() {
    if (t == SEMI) {
        next();
    }
    else if (t == LBRACE) {
        Block();
    }
    else if (t == KW_IF) {
        next();
        match(LPAREN, "(");
        int l = sc->getTokLine();
        int c = sc->getCol();
        TypeInfo cond = Expr();
        Value condValue = lastValue;
        if (semOn && cond.type != TYPE_BOOL)
            throw TSemError("if condition must be of type bool, got " +
                            TypeStr(cond), l, c);

        // Both branches are always parsed; the branch that is not taken
        // is parsed with exec == false.
        bool taken = false;
        if (running()) {
            if (!condValue.has)
                throw TRunError("if condition value is not computed", l, c);
            taken = condValue.b;
        }
        bool savedExec = exec;

        exec = interpOn ? (savedExec && taken) : savedExec;
        match(RPAREN, ")");
        Stmt();

        exec = interpOn ? (savedExec && !taken) : savedExec;
        ElseOpt();

        exec = savedExec;
    }
    else if (t == IDENT) {
        if (lookAhead(1) == LPAREN) {
            CallOwnMethod();
        }
        else {
            LValueInfo lv = LValue();
            StmtTail(lv);
        }
    }
    else {
        error("expected a statement");
    }
}

// 12) StmtTail -> = Expr ;  |  . IDENT ( ) ;
void TParser::StmtTail(const LValueInfo & lv) {
    if (t == ASSIGN) {
        if (semOn && !lv.assignable)
            throw TSemError("left side of \"=\" must be a variable or a class field",
                            lv.line, lv.col);
        next();
        int l = sc->getTokLine();
        int c = sc->getCol();
        TypeInfo rt = Expr();
        Value rv = lastValue;
        if (semOn)
            CheckAssign(lv.t, rt, l, c, "assignment");

        if (running()) {
            if (lv.t.type == TYPE_OBJECT) {
                // Objects are assigned field by field.
                TObject * dst = NULL;
                if (lv.simple) {
                    if (lv.obj->val.has)
                        dst = lv.obj->val.obj;
                }
                else if (lv.robj != NULL) {
                    Value * fv = lv.robj->Find(lv.obj);
                    if (fv != NULL && fv->has)
                        dst = fv->obj;
                }
                if (rv.type != TYPE_OBJECT || rv.obj == NULL)
                    throw TRunError("only an object can be assigned to an object",
                                    lv.line, lv.col);
                std::string srcName = rv.obj->name.empty() ? "object" : rv.obj->name;
                TInterpreter::TraceAssign(lv.path, srcName, rv.obj->clsName,
                                          lv.line, lv.col, scope);
                CopyObject(dst, rv.obj, lv.line, lv.col);
            }
            else if (!lv.simple) {
                TInterpreter::AssignField(lv.robj, lv.obj, rv,
                                          lv.line, lv.col, scope, lv.path);
            }
            else {
                TInterpreter::Assign(lv.obj, rv, lv.line, lv.col, scope);
            }
        }
        match(SEMI, ";");
    }
    else if (t == DOT) {
        next();
        std::string name = lex;
        int l = sc->getTokLine();
        int c = sc->getCol();
        if (semOn) {
            Tree * m = Tree::Cur->SemFindMember(lv.obj, name, l, c);
            if (m->n->type != TYPE_FUNCT)
                throw TSemError("\"" + name + "\" is not a method of class \"" +
                                lv.obj->ref->id + "\"", l, c);
            if (running()) {
                if (lv.receiver == NULL)
                    throw TRunError("method \"" + name + "\" is called on an "
                                    "object that has not been created", l, c);
                RunMethod(m->n, lv.receiver, l, c);
            }
        }
        match(IDENT,  "method name");
        match(LPAREN, "(");
        match(RPAREN, ")");
        match(SEMI,   ";");
    }
    else {
        error("expected '=' or a method call");
    }
}

// IDENT ( ) ;  — inside a method, calls another method of the same object.
void TParser::CallOwnMethod() {
    std::string name = lex;
    int l = sc->getTokLine();
    int c = sc->getCol();

    if (semOn) {
        SemNode * cls = Tree::Cur->EnclosingClass();
        if (cls == NULL)
            throw TSemError("a method can be called without an object only "
                            "inside a class method", l, c);

        SemNode * m = FindClassMember(cls, name, TYPE_FUNCT);
        if (m == NULL)
            throw TSemError("class \"" + cls->id + "\" has no method \"" +
                            name + "\"", l, c);

        if (running()) {
            if (curObj == NULL)
                throw TRunError("method called without an object outside of "
                                "a running method", l, c);
            RunMethod(m, curObj, l, c);
        }
    }

    match(IDENT,  "method name");
    match(LPAREN, "(");
    match(RPAREN, ")");
    match(SEMI,   ";");
}

// 13) ElseOpt -> else Stmt | ε
void TParser::ElseOpt() {
    if (t == KW_ELSE) {
        next();
        Stmt();
    }
}

// 14) LValue -> IDENT ( . IDENT )*
// A trailing `. IDENT (` is a method call and is left for StmtTail.
LValueInfo TParser::LValue() {
    LValueInfo info;
    info.line = sc->getTokLine();
    info.col  = sc->getCol();

    if (semOn) {
        Tree * v = Tree::Cur->SemGetVar(lex, info.line, info.col);
        info.t          = TypeInfo(v->n->type, v->n->ref);
        info.obj        = v->n;
        info.path       = v->n->id;
        info.assignable = true;

        if (interpOn && curObj != NULL && v->n->self != NULL &&
            v->n->self->Up == curObj->clsTree) {
            // A field of the current object: its value lives in the object.
            info.simple = false;
            info.robj   = curObj;
            if (v->n->type == TYPE_OBJECT) {
                Value * fv = curObj->Find(v->n);
                if (fv != NULL && fv->has && fv->obj != NULL)
                    info.receiver = fv->obj;
            }
        }
        else if (v->n->type == TYPE_OBJECT && v->n->val.has &&
                 v->n->val.obj != NULL) {
            info.receiver = v->n->val.obj;
        }
    }
    else {
        info.t          = TypeInfo(TYPE_INT);
        info.assignable = true;
    }
    match(IDENT, "identifier");

    while (t == DOT) {
        if (lookAhead(1) == IDENT && lookAhead(2) == LPAREN) {
            if (semOn && info.t.type != TYPE_OBJECT)
                throw TSemError("a method can only be called on a class object, "
                                "not on a value of type " + TypeStr(info.t),
                                sc->getTokLine(), sc->getCol());
            info.assignable = false;
            info.simple     = false;
            info.t          = TypeInfo(TYPE_VOID);
            break;
        }

        next();                        // '.'
        std::string field = lex;
        int l = sc->getTokLine();
        int c = sc->getCol();

        if (semOn) {
            Tree * m = Tree::Cur->SemFindMember(info.obj, field, l, c);
            if (m->n->type == TYPE_FUNCT)
                throw TSemError("\"" + field + "\" is a class method; "
                                "parentheses are required to call it", l, c);

            info.path += "." + field;

            // Object that stores the field.
            TObject * container = (info.t.type == TYPE_OBJECT)
                                  ? info.receiver : info.robj;
            if (interpOn && container != NULL) {
                if (m->n->type == TYPE_OBJECT) {
                    Value * fv = container->Find(m->n);
                    if (fv == NULL || !fv->has || fv->obj == NULL)
                        throw TRunError("object field \"" + field +
                                        "\" has not been created", l, c);
                    info.receiver = fv->obj;
                }
                else {
                    info.receiver = NULL;
                }
                info.robj = container;
            }

            info.t          = TypeInfo(m->n->type, m->n->ref);
            info.obj        = m->n;
            info.assignable = true;
            info.simple     = false;
        }
        match(IDENT, "field name");
    }
    return info;
}

// ---------------------------------------------------------------------------
// Expressions
//
// Every expression rule returns the static type and leaves the computed value
// (when interpreting) in lastValue. Precedence, from lowest to highest:
//   ||   &&   < <= > >=   == !=   + -   * / %   unary + - !
// ---------------------------------------------------------------------------

// 15) Expr -> AndExpr ( || AndExpr )*
TypeInfo TParser::Expr() {
    TypeInfo a = AndExpr();
    Value va = lastValue;
    // Short circuit: once the result is true, the remaining operands are
    // parsed but not evaluated.
    bool shorted = running() && va.has && va.type == TYPE_BOOL && va.b;
    while (t == OR) {
        int l = sc->getTokLine();
        int c = sc->getCol();
        std::string op = lex;
        next();
        bool savedExec = exec;
        if (shorted)
            exec = false;
        TypeInfo b = AndExpr();
        Value vb = lastValue;
        exec = savedExec;

        a = semOn ? BinaryBool(a, b, l, c, op) : TypeInfo(TYPE_BOOL);
        if (running()) {
            va = shorted ? Value::Bool(true) : TInterpreter::Logic(op, va, vb, l, c);
            if (va.has && va.b)
                shorted = true;
        }
        else {
            va = Value();
        }
    }
    lastValue = va;
    return a;
}

// 16) AndExpr -> RelExpr ( && RelExpr )*
TypeInfo TParser::AndExpr() {
    TypeInfo a = RelExpr();
    Value va = lastValue;
    // Short circuit: once the result is false, the rest is not evaluated.
    bool shorted = running() && va.has && va.type == TYPE_BOOL && !va.b;
    while (t == AND) {
        int l = sc->getTokLine();
        int c = sc->getCol();
        std::string op = lex;
        next();
        bool savedExec = exec;
        if (shorted)
            exec = false;
        TypeInfo b = RelExpr();
        Value vb = lastValue;
        exec = savedExec;

        a = semOn ? BinaryBool(a, b, l, c, op) : TypeInfo(TYPE_BOOL);
        if (running()) {
            va = shorted ? Value::Bool(false) : TInterpreter::Logic(op, va, vb, l, c);
            if (va.has && !va.b)
                shorted = true;
        }
        else {
            va = Value();
        }
    }
    lastValue = va;
    return a;
}

// 17) RelExpr -> EqExpr ( ( < | <= | > | >= ) EqExpr )*
TypeInfo TParser::RelExpr() {
    TypeInfo a = EqExpr();
    Value va = lastValue;
    while (t == LT || t == LE || t == GT || t == GE) {
        int l = sc->getTokLine();
        int c = sc->getCol();
        std::string op = lex;
        next();
        TypeInfo b = EqExpr();
        Value vb = lastValue;
        if (semOn && (!IsNum(a.type) || !IsNum(b.type)))
            throw TSemError("comparison operator \"" + op + "\" is not defined "
                            "for types " + TypeStr(a) + " and " + TypeStr(b), l, c);
        a  = TypeInfo(TYPE_BOOL, NULL, true);
        va = running() ? TInterpreter::Compare(op, va, vb, l, c) : Value();
    }
    lastValue = va;
    return a;
}

// 18) EqExpr -> AddExpr ( ( == | != ) AddExpr )*
TypeInfo TParser::EqExpr() {
    TypeInfo a = AddExpr();
    Value va = lastValue;
    while (t == EQ || t == NEQ) {
        int l = sc->getTokLine();
        int c = sc->getCol();
        std::string op = lex;
        next();
        TypeInfo b = AddExpr();
        Value vb = lastValue;
        if (semOn) {
            bool ok;
            if (a.type == TYPE_OBJECT || b.type == TYPE_OBJECT)
                ok = a.type == TYPE_OBJECT && b.type == TYPE_OBJECT && a.cls == b.cls;
            else if (a.type == TYPE_BOOL || b.type == TYPE_BOOL)
                ok = a.type == TYPE_BOOL && b.type == TYPE_BOOL;
            else
                ok = IsNum(a.type) && IsNum(b.type);

            if (!ok)
                throw TSemError("operator \"" + op + "\" is not defined for "
                                "types " + TypeStr(a) + " and " + TypeStr(b), l, c);
        }
        a  = TypeInfo(TYPE_BOOL, NULL, true);
        va = running() ? TInterpreter::Compare(op, va, vb, l, c) : Value();
    }
    lastValue = va;
    return a;
}

// 19) AddExpr -> MulExpr ( ( + | - ) MulExpr )*
TypeInfo TParser::AddExpr() {
    TypeInfo a = MulExpr();
    Value va = lastValue;
    while (t == PLUS || t == MINUS) {
        int l = sc->getTokLine();
        int c = sc->getCol();
        std::string op = lex;
        next();
        TypeInfo b = MulExpr();
        Value vb = lastValue;
        a  = semOn ? BinaryNum(a, b, l, c, op) : ArithResult(a, b);
        va = running() ? TInterpreter::Arith(op, va, vb, l, c) : Value();
    }
    lastValue = va;
    return a;
}

// 20) MulExpr -> UnaryExpr ( ( * | / | % ) UnaryExpr )*
TypeInfo TParser::MulExpr() {
    TypeInfo a = UnaryExpr();
    Value va = lastValue;
    while (t == MULT || t == DIV || t == MOD) {
        int code = t;
        int l = sc->getTokLine();
        int c = sc->getCol();
        std::string op = lex;
        next();
        TypeInfo b = UnaryExpr();
        Value vb = lastValue;
        if (semOn) {
            a = BinaryNum(a, b, l, c, op);
            if (code == MOD && a.type != TYPE_INT)
                throw TSemError("operator \"%\" requires integer operands", l, c);
        }
        else {
            a = ArithResult(a, b);
        }
        va = running() ? TInterpreter::Arith(op, va, vb, l, c) : Value();
    }
    lastValue = va;
    return a;
}

// 21) UnaryExpr -> ( + | - | ! ) Primary | Primary
// Unary operators do not nest: `--x` and `!!x` are syntax errors.
TypeInfo TParser::UnaryExpr() {
    if (t != PLUS && t != MINUS && t != NOT)
        return Primary();

    bool negation = (t == NOT);
    int l = sc->getTokLine();
    int c = sc->getCol();
    std::string op = lex;
    next();
    TypeInfo a = Primary();
    Value va = lastValue;

    if (semOn) {
        if (negation && a.type != TYPE_BOOL)
            throw TSemError("logical negation \"!\" requires type bool, got " +
                            TypeStr(a), l, c);
        if (!negation && !IsNum(a.type))
            throw TSemError("unary operator \"" + op + "\" is not defined "
                            "for type " + TypeStr(a), l, c);
    }
    lastValue = running() ? TInterpreter::Unary(op, va, l, c) : Value();

    if (negation)
        return TypeInfo(TYPE_BOOL);
    return TypeInfo(a.type == TYPE_FLOAT ? TYPE_FLOAT : TYPE_INT);
}

// 22) Primary -> LValue | Constant | ( Expr )
TypeInfo TParser::Primary() {
    if (t == IDENT) {
        LValueInfo lv = LValue();
        if (!running())
            lastValue = Value();
        else if (lv.simple)
            lastValue = TInterpreter::Load(lv.obj, lv.line, lv.col);
        else
            lastValue = TInterpreter::LoadField(lv.robj, lv.obj, lv.line, lv.col);
        return lv.t;
    }
    if (t == DEC_CONST || t == REAL_CONST || t == BOOL_CONST)
        return Constant();
    if (t == LPAREN) {
        next();
        TypeInfo ti = Expr();      // the value is already in lastValue
        match(RPAREN, ")");
        return ti;
    }
    error("expected a primary expression");
}

// 23) Constant -> DEC_CONST | REAL_CONST | BOOL_CONST
TypeInfo TParser::Constant() {
    TypeInfo ti;
    Value    v;
    if (t == DEC_CONST) {
        ti = TypeInfo(TYPE_INT);
        v  = Value::Int(atoi(lex));
    }
    else if (t == REAL_CONST) {
        ti = TypeInfo(TYPE_FLOAT);
        v  = Value::Float((float)atof(lex));
    }
    else if (t == BOOL_CONST) {
        ti = TypeInfo(TYPE_BOOL);
        v  = Value::Bool(strcmp(lex, "true") == 0);
    }
    else {
        error("expected a constant");
    }
    lastValue = running() ? v : Value();
    next();
    return ti;
}

// ---------------------------------------------------------------------------
// Objects at runtime
// ---------------------------------------------------------------------------

// Member of a class with the given name and kind, or NULL.
SemNode * TParser::FindClassMember(SemNode * cls, const std::string & name,
                                   DATA_TYPE type) {
    if (cls == NULL || cls->self == NULL)
        return NULL;
    for (Tree * p = cls->self->Left; p != NULL; p = p->Right)
        if (p->n != NULL && p->n->type == type && p->n->id == name)
            return p->n;
    return NULL;
}

SemNode * TParser::FindCtor(SemNode * cls) {
    return cls == NULL ? NULL : FindClassMember(cls, cls->id, TYPE_FUNCT);
}

SemNode * TParser::FindDtor(SemNode * cls) {
    return cls == NULL ? NULL : FindClassMember(cls, "~" + cls->id, TYPE_FUNCT);
}

// Create an object: fields get their default values, object fields are created
// recursively, then the constructor runs.
TObject * TParser::CreateObject(SemNode * cls, int line, int col,
                                const std::string & name) {
    if (cls == NULL || cls->self == NULL)
        throw TRunError("unknown object class", line, col);

    TObject * o  = new TObject();
    o->clsName   = cls->id;
    o->name      = name;
    o->scopeName = cls->id + (name.empty() ? "" : " " + name);
    o->clsTree   = cls->self;

    for (Tree * p = cls->self->Left; p != NULL; p = p->Right) {
        SemNode * f = p->n;
        if (f == NULL)
            continue;
        if (f->type != TYPE_INT && f->type != TYPE_FLOAT &&
            f->type != TYPE_BOOL && f->type != TYPE_OBJECT)
            continue;

        Value def;
        if (f->type == TYPE_OBJECT) {
            // Member objects are constructed before the enclosing object.
            TObject * sub = CreateObject(f->ref, f->line, f->col,
                                         name.empty() ? f->id : name + "." + f->id);
            def = Value::Object(sub);
        }
        else if (f->val.has) {
            def = f->val;   // value of the field initializer
        }
        o->fields.push_back(std::make_pair(f, def));
    }

    SemNode * ctor = FindCtor(cls);
    if (ctor != NULL) {
        if (ctor->isPrivate && Tree::Cur->EnclosingClass() != cls) {
            delete o;
            throw TSemError("constructor of class \"" + cls->id +
                            "\" is private and not accessible outside the class",
                            line, col);
        }
        RunMethod(ctor, o, line, col);
    }
    return o;
}

// Destroy an object: run its destructor, then destroy member objects in reverse order.
void TParser::DestroyObject(TObject * obj) {
    if (obj == NULL)
        return;

    SemNode * dtor = FindDtor(obj->clsTree->n);
    if (dtor != NULL) {
        if (dtor->isPrivate && Tree::Cur->EnclosingClass() != obj->clsTree->n)
            throw TSemError("destructor of class \"" + obj->clsName +
                            "\" is private and not accessible outside the class",
                            dtor->line, dtor->col);
        RunMethod(dtor, obj, dtor->line, dtor->col);
    }

    for (int i = (int)obj->fields.size() - 1; i >= 0; i--) {
        Value & v = obj->fields[i].second;
        if (v.type == TYPE_OBJECT && v.has && v.obj != NULL) {
            DestroyObject(v.obj);
            v.obj = NULL;
            v.has = false;
        }
    }
    delete obj;
}

// Member-wise copy of `src` into `dst` (both must be of the same class).
void TParser::CopyObject(TObject * dst, TObject * src, int line, int col) {
    if (dst == NULL || src == NULL)
        throw TRunError("assignment of an object that has not been created",
                        line, col);
    if (dst->clsName != src->clsName)
        throw TRunError("cannot assign an object of class \"" + src->clsName +
                        "\" to an object of class \"" + dst->clsName + "\"",
                        line, col);

    for (size_t i = 0; i < dst->fields.size(); i++) {
        SemNode * f = dst->fields[i].first;
        Value * sv = src->Find(f);
        if (sv == NULL || !sv->has)
            continue;

        std::string dstPath = dst->name.empty() ? f->id : dst->name + "." + f->id;
        std::string srcPath = src->name.empty() ? f->id : src->name + "." + f->id;
        if (f->type == TYPE_OBJECT) {
            if (sv->obj != NULL) {
                TInterpreter::TraceCopy(dstPath, srcPath, "object " + f->ref->id,
                                        "object", line, col, scope);
                CopyObject(dst->fields[i].second.obj, sv->obj, line, col);
            }
        }
        else {
            dst->fields[i].second = *sv;
            TInterpreter::TraceCopy(dstPath, srcPath, ValueToString(*sv),
                                    TypeName(f->type), line, col, scope);
        }
    }
}

// Destroy the objects declared directly in `scope`, in reverse declaration order.
void TParser::DestroyScopeObjects(Tree * scope) {
    if (scope == NULL)
        return;

    std::vector<Tree *> kids;
    for (Tree * p = scope->Left; p != NULL; p = p->Right)
        kids.push_back(p);

    for (int i = (int)kids.size() - 1; i >= 0; i--) {
        SemNode * n = kids[i]->n;
        if (n != NULL && n->type == TYPE_OBJECT && n->val.has && n->val.obj != NULL) {
            DestroyObject(n->val.obj);
            n->val.obj = NULL;
            n->val.has = false;
        }
    }
}

// Execute the body of a method, constructor or destructor for `obj`.
// The body is re-parsed from its saved position by a nested parser that
// shares the semantic tree with this one.
void TParser::RunMethod(SemNode * m, TObject * obj, int line, int col) {
    if (m == NULL || m->bodyPos < 0)
        throw TRunError("method body not found", line, col);

    // Guard against unbounded recursion.
    static const int MAX_DEPTH = 200;
    static int depth = 0;
    if (depth >= MAX_DEPTH)
        throw TRunError("maximum method call depth exceeded "
                        "(possible infinite recursion)", line, col);
    struct DepthGuard {
        DepthGuard()  { depth++; }
        ~DepthGuard() { depth--; }
    } guard;

    TObject    * savedObj   = curObj;
    Tree       * savedCur   = Tree::Cur;
    const char * savedScope = scope;

    TScanner * ms = new TScanner(fileName.c_str());
    ms->setPos(m->bodyPos);
    ms->setLine(m->bodyLine);
    TParser * mp = new TParser(ms, true, true, false);

    mp->curObj = obj;
    mp->scope  = (obj != NULL) ? obj->scopeName.c_str() : "method";
    Tree::Cur  = (obj != NULL) ? obj->clsTree : savedCur;

    try {
        mp->Block();
    }
    catch (...) {
        delete mp;
        delete ms;
        Tree::Cur = savedCur;
        curObj    = savedObj;
        scope     = savedScope;
        throw;
    }

    // The nested parser must be deleted before Tree::Cur is restored:
    // deleting its (empty) root resets Tree::Cur.
    delete mp;
    delete ms;

    Tree::Cur = savedCur;
    curObj    = savedObj;
    scope     = savedScope;
}

// ---------------------------------------------------------------------------
// Type checking
// ---------------------------------------------------------------------------

// Arithmetic: both operands numeric; the result is float if either one is float.
TypeInfo TParser::BinaryNum(const TypeInfo & a, const TypeInfo & b,
                            int line, int col, const std::string & op) {
    if (!IsNum(a.type) || !IsNum(b.type))
        throw TSemError("operator \"" + op + "\" is not defined for types " +
                        TypeStr(a) + " and " + TypeStr(b), line, col);
    return ArithResult(a, b);
}

// Logical: both operands must be bool.
TypeInfo TParser::BinaryBool(const TypeInfo & a, const TypeInfo & b,
                             int line, int col, const std::string & op) {
    if (a.type != TYPE_BOOL || b.type != TYPE_BOOL)
        throw TSemError("operator \"" + op + "\" is not defined for types " +
                        TypeStr(a) + " and " + TypeStr(b), line, col);
    return TypeInfo(TYPE_BOOL);
}

// Assignment and initialization compatibility.
void TParser::CheckAssign(const TypeInfo & dst, const TypeInfo & src,
                          int line, int col, const std::string & ctx) {
    if (src.type == TYPE_VOID)
        throw TSemError("cannot use a value of type void in " + ctx, line, col);
    // A comparison result may be stored in a numeric variable as 0/1, like in C.
    if (IsNum(dst.type) && src.type == TYPE_BOOL && src.fromComparison)
        return;
    if (!TypesCompatible(dst.type, dst.cls, src.type, src.cls))
        throw TSemError("incompatible types in " + ctx + ": " +
                        TypeStr(dst) + " = " + TypeStr(src), line, col);
}
