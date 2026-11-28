#include "SemTree.h"

Tree * Tree::Cur = NULL;

SemNode::~SemNode() {
    if (type == TYPE_OBJECT && val.has)
        delete val.obj;
}

TObject::~TObject() {
    for (size_t i = 0; i < fields.size(); i++) {
        const Value & v = fields[i].second;
        if (v.type == TYPE_OBJECT && v.has)
            delete v.obj;
    }
}

Value * TObject::Find(const SemNode * field) {
    for (size_t i = 0; i < fields.size(); i++)
        if (fields[i].first == field)
            return &fields[i].second;
    return NULL;
}

std::string ValueToString(const Value & v) {
    char buf[64];
    switch (v.type) {
        case TYPE_INT:   snprintf(buf, sizeof(buf), "%d", v.i); return buf;
        case TYPE_FLOAT: snprintf(buf, sizeof(buf), "%g", v.f); return buf;
        case TYPE_BOOL:  return v.b ? "true" : "false";
        default:         return "?";
    }
}

const char * TypeName(DATA_TYPE t) {
    switch (t) {
        case TYPE_INT:    return "int";
        case TYPE_FLOAT:  return "float";
        case TYPE_BOOL:   return "bool";
        case TYPE_VOID:   return "void";
        case TYPE_CLASS:  return "class";
        case TYPE_OBJECT: return "object";
        case TYPE_FUNCT:  return "function";
        case TYPE_SCOPE:  return "scope";
        default:          return "unknown type";
    }
}

std::string TypeNameOf(const SemNode * n) {
    if (n == NULL)
        return "none";
    if (n->type == TYPE_OBJECT)
        return std::string("object of class ") + (n->ref ? n->ref->id : "?");
    if (n->type == TYPE_FUNCT)
        return "void (method)";
    if (n->type == TYPE_CLASS)
        return std::string("class ") + n->id;
    return TypeName(n->type);
}

bool TypesCompatible(DATA_TYPE dst, SemNode * dstCls,
                     DATA_TYPE src, SemNode * srcCls) {
    if (dst == src)
        return dst != TYPE_OBJECT || dstCls == srcCls;
    bool dstNum = (dst == TYPE_INT || dst == TYPE_FLOAT);
    bool srcNum = (src == TYPE_INT || src == TYPE_FLOAT);
    return dstNum && srcNum;
}

Tree::Tree(Tree * l, Tree * r, Tree * u, SemNode * d)
    : n(d), Up(u), Left(l), Right(r) {
    if (d != NULL)
        d->self = this;
}

// A node owns its entry, its children and its right siblings.
Tree::~Tree() {
    if (Up == NULL)
        Cur = NULL;      // the root is being deleted: Cur would dangle
    delete n;
    delete Left;
    delete Right;
}

Tree * Tree::SetLeft(SemNode * d) {
    Left = new Tree(NULL, NULL, this, d);
    return Left;
}

Tree * Tree::SetRight(SemNode * d) {
    return AddChild(new Tree(NULL, NULL, this, d));
}

Tree * Tree::AddChild(Tree * child) {
    child->Up = this;
    if (Left == NULL) {
        Left = child;
        return child;
    }
    Tree * p = Left;
    while (p->Right != NULL)
        p = p->Right;
    p->Right = child;
    return child;
}

// Search the direct children of `from`; anonymous scopes are skipped.
Tree * Tree::FindUpOneLevel(Tree * from, const std::string & id) {
    if (from == NULL)
        return NULL;
    for (Tree * p = from->Left; p != NULL; p = p->Right)
        if (p->n != NULL && p->n->type != TYPE_SCOPE && p->n->id == id)
            return p;
    return NULL;
}

// Block-structured lookup: the current scope first, then the enclosing ones.
Tree * Tree::FindUp(Tree * from, const std::string & id) {
    for (Tree * s = from; s != NULL; s = s->Up) {
        Tree * r = FindUpOneLevel(s, id);
        if (r != NULL)
            return r;
    }
    return NULL;
}

bool Tree::DupControl(Tree * addr, const std::string & a) {
    return FindUpOneLevel(addr, a) != NULL;
}

// Declare an identifier in the current scope, rejecting redeclarations.
Tree * Tree::SemInclude(const std::string & a, DATA_TYPE t, int line, int col) {
    Tree * old = FindUpOneLevel(Cur, a);
    if (old != NULL) {
        char buf[512];
        snprintf(buf, sizeof(buf),
                 "redeclaration of identifier \"%s\" "
                 "(previously declared at line %d, column %d)",
                 a.c_str(), old->n->line, old->n->col);
        throw TSemError(buf, line, col);
    }

    SemNode * d = new SemNode(a, t, line, col);
    if (Cur == NULL) {
        Cur = new Tree(NULL, NULL, NULL, d);
        return Cur;
    }
    return Cur->SetRight(d);
}

// Find a visible variable; class and method names are not variables.
Tree * Tree::SemGetVar(const std::string & a, int line, int col) {
    Tree * v = FindUp(Cur, a);
    if (v == NULL)
        throw TSemError("identifier \"" + a + "\" is not declared", line, col);
    if (v->n->type == TYPE_FUNCT)
        throw TSemError("\"" + a + "\" is a method, not a variable", line, col);
    if (v->n->type == TYPE_CLASS)
        throw TSemError("\"" + a + "\" is a class name, not a variable", line, col);
    return v;
}

Tree * Tree::SemGetClass(const std::string & a, int line, int col) {
    Tree * v = FindUp(Cur, a);
    if (v == NULL || v->n->type != TYPE_CLASS)
        throw TSemError("class \"" + a + "\" is not declared", line, col);
    return v;
}

// Find a member of the object's class; private members are visible
// only inside methods of the same class.
Tree * Tree::SemFindMember(SemNode * obj, const std::string & a,
                           int line, int col) {
    if (obj == NULL || obj->ref == NULL)
        throw TSemError("member \"" + a + "\" can only be accessed on a class object",
                        line, col);

    const std::string & cls = obj->ref->id;
    for (Tree * p = obj->ref->self->Left; p != NULL; p = p->Right) {
        if (p->n == NULL || p->n->type == TYPE_SCOPE || p->n->id != a)
            continue;
        if (p->n->isPrivate && EnclosingClass() != obj->ref)
            throw TSemError("member \"" + a + "\" of class \"" + cls +
                            "\" is private and not accessible outside the class",
                            line, col);
        return p;
    }
    throw TSemError("class \"" + cls + "\" has no member \"" + a + "\"", line, col);
}

SemNode * Tree::EnclosingClass() {
    for (Tree * s = Cur; s != NULL; s = s->Up)
        if (s->n != NULL && s->n->type == TYPE_CLASS)
            return s->n;
    return NULL;
}

// Open a new scope (compound statement or method body).
Tree * Tree::SemEnterBlock(int line, int col) {
    Tree * b = new Tree(NULL, NULL, Cur, new SemNode("", TYPE_SCOPE, line, col));
    if (Cur != NULL)
        Cur->AddChild(b);
    Cur = b;
    return b;
}

// Close the current scope. With freeBlock the scope and its entries are deleted,
// which is what the interpreter needs; the analyzer keeps them for printing.
void Tree::SemExitBlock(bool freeBlock) {
    if (Cur == NULL || Cur->Up == NULL)
        return;

    Tree * block  = Cur;
    Tree * parent = block->Up;
    Cur = parent;

    if (!freeBlock)
        return;

    // Unlink the block first so that deleting it does not delete its siblings.
    if (parent->Left == block) {
        parent->Left = block->Right;
    }
    else {
        Tree * prev = parent->Left;
        while (prev != NULL && prev->Right != block)
            prev = prev->Right;
        if (prev != NULL)
            prev->Right = block->Right;
    }
    block->Right = NULL;
    delete block;
}

static Tree * RootOf(Tree * t) {
    while (t != NULL && t->Up != NULL)
        t = t->Up;
    return t;
}

void Tree::Print(FILE * out) {
    Tree * root = RootOf(Cur);
    if (root == NULL)
        return;
    fprintf(out, "semantic tree:\n");
    fprintf(out, "  { global scope (line %d)\n", root->n ? root->n->line : 1);
    root->PrintRec(2, out, false);
}

void Tree::PrintTrace(FILE * out) {
    Tree * root = RootOf(Cur);
    if (root == NULL)
        return;
    fprintf(out, "semantic tree:\n");
    fprintf(out, "  { global scope (line %d)%s\n", root->n ? root->n->line : 1,
            root == Cur ? "   <-- current scope" : "");
    root->PrintRec(2, out, true);
}

// Print the children of this node indented by `level`.
// withValues: print variable values and mark the current scope instead of
// printing access specifiers.
void Tree::PrintRec(int level, FILE * out, bool withValues) {
    for (Tree * p = Left; p != NULL; p = p->Right) {
        for (int i = 0; i < level; i++)
            fprintf(out, "  ");

        const SemNode * d = p->n;
        if (d == NULL) {
            fprintf(out, "?");
        }
        else if (d->type == TYPE_SCOPE) {
            fprintf(out, "{ block (line %d, column %d)", d->line, d->col);
        }
        else {
            fprintf(out, "%s : %s", d->id.c_str(), TypeNameOf(d).c_str());
            if (withValues && d->val.has)
                fprintf(out, " = %s", ValueToString(d->val).c_str());
            if (!withValues && d->isPrivate)
                fprintf(out, " [private]");
            fprintf(out, " (line %d, column %d)", d->line, d->col);
        }
        if (withValues && p == Cur)
            fprintf(out, "   <-- current scope");
        fprintf(out, "\n");

        p->PrintRec(level + 1, out, withValues);
    }
}
