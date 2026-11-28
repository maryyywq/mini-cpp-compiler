#pragma once

#include "defs.h"
#include <string>
#include <vector>

// Kinds of entries and values stored in the semantic tree.
enum DATA_TYPE {
    TYPE_INT    = 1,   // integer
    TYPE_FLOAT  = 2,   // floating point
    TYPE_BOOL   = 3,   // boolean
    TYPE_VOID   = 4,   // no value (method result)
    TYPE_CLASS  = 5,   // class name; ref == NULL
    TYPE_OBJECT = 6,   // variable or field of a class type; ref -> class entry
    TYPE_FUNCT  = 7,   // method or main; ref -> owning class entry
    TYPE_SCOPE  = 8    // anonymous scope: a block or a method body
};

class Tree;
struct TObject;

// A runtime value computed by the interpreter.
struct Value {
    DATA_TYPE type;   // value type
    bool      has;    // false until the value has been computed
    union {
        int      i;   // TYPE_INT
        float    f;   // TYPE_FLOAT
        bool     b;   // TYPE_BOOL
        TObject *obj; // TYPE_OBJECT
    };

    Value() : type(TYPE_VOID), has(false), i(0) {}

    static Value Int(int v)          { Value r; r.type = TYPE_INT;    r.has = true; r.i = v;   return r; }
    static Value Float(float v)      { Value r; r.type = TYPE_FLOAT;  r.has = true; r.f = v;   return r; }
    static Value Bool(bool v)        { Value r; r.type = TYPE_BOOL;   r.has = true; r.b = v;   return r; }
    static Value Object(TObject * o) { Value r; r.type = TYPE_OBJECT; r.has = true; r.obj = o; return r; }
};

// Text form of a value for output and tests: 5, 2.5, true.
std::string ValueToString(const Value & v);

// A symbol table entry (the payload of a semantic tree node).
struct SemNode {
    std::string id;        // identifier ("" for a scope)
    DATA_TYPE   type;      // entry kind
    bool        isPrivate; // class member declared under `private:`
    int         line;      // declaration line (for diagnostics)
    int         col;       // declaration column (for diagnostics)
    SemNode    *ref;       // class entry for objects and methods
    Tree       *self;      // tree node that owns this entry
    Value       val;       // value computed by the interpreter
    int         bodyPos;   // position of the '{' of a method body
    int         bodyLine;  // line of the '{' of a method body

    SemNode(const std::string & a, DATA_TYPE t, int l, int c,
            SemNode * r = NULL)
        : id(a), type(t), isPrivate(false), line(l), col(c),
          ref(r), self(NULL), bodyPos(-1), bodyLine(0) {}

    // A variable of a class type owns its object. Normally the interpreter
    // destroys it (running the destructor) when the scope ends; this only
    // releases memory left behind when execution stops with an error.
    ~SemNode();
};

// A class instance: every object stores its own field values.
struct TObject {
    std::string clsName;   // class name
    std::string name;      // variable name or field path: g1, o.b
    std::string scopeName; // label used in trace output: "G g1"
    Tree       *clsTree;   // class node in the semantic tree
    std::vector<std::pair<SemNode *, Value> > fields; // field -> value

    TObject() : clsTree(NULL) {}
    // An object owns its member objects (fields of a class type).
    ~TObject();

    // Value slot of the given class field, or NULL.
    Value * Find(const SemNode * field);

private:
    TObject(const TObject &);              // objects are never copied
    TObject & operator=(const TObject &);
};

// Tree-shaped symbol table.
// Left points to the first nested entry, Right to the next entry on the same level.
class Tree {
public:
    SemNode *n;      // entry stored in this node
    Tree    *Up;     // enclosing scope
    Tree    *Left;   // first child (first nested entry)
    Tree    *Right;  // next sibling on the same level

    static Tree *Cur;   // current scope during translation

    Tree(Tree * l, Tree * r, Tree * u, SemNode * d);
    ~Tree();

    // Construction.
    Tree * SetLeft(SemNode * d);    // create the first child of this node
    Tree * SetRight(SemNode * d);   // append a child to this node
    Tree * AddChild(Tree * child);  // append an existing node as a child

    // Lookup.
    Tree * FindUp(Tree * from, const std::string & id);
    Tree * FindUpOneLevel(Tree * from, const std::string & id);

    // Semantic actions (context condition checks).
    Tree * SemInclude(const std::string & a, DATA_TYPE t, int line, int col);
    Tree * SemGetVar(const std::string & a, int line, int col);
    Tree * SemGetClass(const std::string & a, int line, int col);
    Tree * SemFindMember(SemNode * obj, const std::string & a,
                         int line, int col);
    bool   DupControl(Tree * addr, const std::string & a);
    Tree * SemEnterBlock(int line, int col);
    void   SemExitBlock(bool freeBlock = false);

    // Class whose body contains the current scope, or NULL outside of classes.
    SemNode * EnclosingClass();

    // Print the whole tree with declaration positions.
    void Print(FILE * out = stdout);
    // Print the whole tree with variable values and a marker on the current scope.
    void PrintTrace(FILE * out = stdout);

private:
    void PrintRec(int level, FILE * out, bool withValues);
};

// Type name for diagnostics and tree output.
const char * TypeName(DATA_TYPE t);

// Type name of an entry, including the class name where relevant.
std::string TypeNameOf(const SemNode * n);

// Assignment compatibility: int and float convert to each other, bool only to bool,
// objects only to objects of the same class.
bool TypesCompatible(DATA_TYPE dst, SemNode * dstCls,
                     DATA_TYPE src, SemNode * srcCls);
