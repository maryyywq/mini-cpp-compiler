// Semantic analysis tests:
//   * programs from tests/data/semantic_programs.txt (lexical, syntax and
//     semantic errors with their exact locations);
//   * unit tests of the semantic tree (symbol table) itself;
//   * the structure of the tree built by the parser for a sample program.
#include "test_framework.h"

using test::Check;
using test::Contains;

namespace {

// Call f() and report whether it threw a TError; the error is stored in *err.
template <class F>
bool Throws(F f, TError * err = NULL) {
    try {
        f();
    }
    catch (const TError & e) {
        if (err)
            *err = e;
        return true;
    }
    return false;
}

Tree * NewRoot() {
    Tree * root = new Tree(NULL, NULL, NULL, new SemNode("", TYPE_SCOPE, 1, 1));
    Tree::Cur = root;
    return root;
}

void DeclarationTests() {
    Tree * root = NewRoot();
    root->SemInclude("x", TYPE_INT, 1, 1);
    root->SemInclude("y", TYPE_FLOAT, 1, 5);

    Tree * x = root->FindUp(root, "x");
    Check(x != NULL && x->n->type == TYPE_INT, "tree: find a declared name");
    Check(root->FindUp(root, "z") == NULL, "tree: undeclared name is not found");
    Check(root->DupControl(root, "x"), "tree: duplicate detected");
    Check(!root->DupControl(root, "z"), "tree: no duplicate");
    Check(x->n->line == 1 && x->n->col == 1, "tree: declaration position is stored");

    TError e("", 0, 0);
    bool thrown = Throws([&]() { root->SemInclude("x", TYPE_BOOL, 3, 9); }, &e);
    Check(thrown && e.line == 3 && e.col == 9 && Contains(e.message, "redeclaration"),
          "tree: redeclaration in the same scope");
    delete root;
}

void ScopeTests() {
    Tree * root = NewRoot();
    root->SemInclude("a", TYPE_INT, 1, 1);

    Tree * blk = root->SemEnterBlock(2, 1);
    Check(Tree::Cur == blk && blk->Up == root, "tree: enter a block");
    Check(blk->FindUp(blk, "a") != NULL, "tree: outer name is visible in a block");
    Check(blk->FindUpOneLevel(blk, "a") == NULL,
          "tree: outer name is not on the current level");

    blk->SemInclude("a", TYPE_FLOAT, 3, 9);
    Tree * inner = blk->FindUp(blk, "a");
    Check(inner != NULL && inner->n->type == TYPE_FLOAT && inner->n->line == 3,
          "tree: inner declaration hides the outer one");

    blk->SemInclude("b", TYPE_BOOL, 4, 9);
    Tree::Cur->SemExitBlock();
    Check(Tree::Cur == root, "tree: leave a block");

    Tree * outer = root->FindUp(root, "a");
    Check(outer != NULL && outer->n->type == TYPE_INT,
          "tree: outer name is visible again after the block");
    Check(root->FindUp(root, "b") == NULL, "tree: block names are not visible outside");
    delete root;
}

void VariableLookupTests() {
    Tree * root = NewRoot();
    root->SemInclude("f", TYPE_FUNCT, 1, 1);

    TError e("", 0, 0);
    bool thrown = Throws([&]() { root->SemGetVar("f", 2, 3); }, &e);
    Check(thrown && Contains(e.message, "not a variable"),
          "tree: SemGetVar rejects a method name");

    thrown = Throws([&]() { root->SemGetVar("z", 4, 7); }, &e);
    Check(thrown && e.line == 4 && e.col == 7 && Contains(e.message, "not declared"),
          "tree: SemGetVar reports an undeclared name with its position");
    delete root;
}

void ClassMemberTests() {
    Tree * root = NewRoot();

    Tree    * cls    = root->SemInclude("Point", TYPE_CLASS, 1, 7);
    SemNode * clsRec = cls->n;

    Tree::Cur = cls;
    cls->SemInclude("x", TYPE_INT, 3, 9);
    cls->SemInclude("visible", TYPE_BOOL, 4, 9)->n->isPrivate = true;
    cls->SemInclude("move", TYPE_FUNCT, 5, 10)->n->ref = clsRec;
    Tree::Cur = root;

    Check(root->SemGetClass("Point", 8, 5) != NULL, "tree: find a class");
    TError e("", 0, 0);
    bool thrown = Throws([&]() { root->SemGetClass("Unknown", 8, 5); }, &e);
    Check(thrown && e.line == 8 && e.col == 5,
          "tree: undeclared class is reported with its position");

    Tree * obj = root->SemInclude("p", TYPE_OBJECT, 9, 5);
    obj->n->ref = clsRec;

    Tree * fx = root->SemFindMember(obj->n, "x", 10, 7);
    Check(fx != NULL && fx->n->type == TYPE_INT, "tree: find a class field");
    Tree * fm = root->SemFindMember(obj->n, "move", 10, 7);
    Check(fm != NULL && fm->n->type == TYPE_FUNCT, "tree: find a class method");

    thrown = Throws([&]() { root->SemFindMember(obj->n, "z", 11, 7); }, &e);
    Check(thrown && e.line == 11 && e.col == 7 && Contains(e.message, "has no member"),
          "tree: missing class member is reported with its position");

    thrown = Throws([&]() { root->SemFindMember(NULL, "z", 12, 3); }, &e);
    Check(thrown && Contains(e.message, "only be accessed on a class object"),
          "tree: member access on a non-object");

    thrown = Throws([&]() { root->SemFindMember(obj->n, "visible", 13, 7); }, &e);
    Check(thrown && e.line == 13 && e.col == 7 && Contains(e.message, "private"),
          "tree: private member is not accessible outside the class");

    Tree::Cur = cls;
    Tree * body = Tree::Cur->SemEnterBlock(14, 5);
    Check(Tree::Cur == body, "tree: enter a method body");
    thrown = Throws([&]() { Tree::Cur->SemFindMember(obj->n, "visible", 15, 9); });
    Check(!thrown, "tree: private member is accessible in a method of its class");
    Tree::Cur->SemExitBlock();
    Tree::Cur = root;
    delete root;
}

void CompatibilityTests() {
    SemNode clsA("A", TYPE_CLASS, 1, 1);
    SemNode clsB("B", TYPE_CLASS, 1, 1);

    Check(TypesCompatible(TYPE_INT, NULL, TYPE_INT, NULL), "types: int = int");
    Check(TypesCompatible(TYPE_FLOAT, NULL, TYPE_INT, NULL), "types: float = int");
    Check(TypesCompatible(TYPE_INT, NULL, TYPE_FLOAT, NULL), "types: int = float");
    Check(!TypesCompatible(TYPE_BOOL, NULL, TYPE_INT, NULL),
          "types: bool = int is rejected");
    Check(!TypesCompatible(TYPE_INT, NULL, TYPE_BOOL, NULL),
          "types: int = bool is rejected");
    Check(TypesCompatible(TYPE_OBJECT, &clsA, TYPE_OBJECT, &clsA),
          "types: object = object of the same class");
    Check(!TypesCompatible(TYPE_OBJECT, &clsA, TYPE_OBJECT, &clsB),
          "types: object = object of another class is rejected");
}

void PrintTests() {
    Tree * root = NewRoot();
    root->SemInclude("a", TYPE_INT, 1, 1);
    Tree * blk = root->SemEnterBlock(2, 1);
    blk->SemInclude("b", TYPE_BOOL, 3, 9)->n->isPrivate = true;
    Tree::Cur->SemExitBlock();

    const std::string path = test::TempPath("tree.txt");
    FILE * f = fopen(path.c_str(), "w");
    if (f != NULL) {
        root->Print(f);
        fclose(f);
    }
    Check(f != NULL, "print: tree is printed");
    Check(Tree::Cur == root, "print: current node is unchanged");

    std::string text = test::ReadFile(path);
    Check(Contains(text, "global scope"), "print: tree header");
    Check(Contains(text, "a : int"), "print: global variable");
    Check(Contains(text, "b : bool [private]"), "print: nested entry marked private");

    delete root;
    Check(Tree::Cur == NULL, "tree: deleting the root resets the current node");
}

// The tree built by the parser for a small but complete program.
void StructureTests() {
    const std::string src =
        "class Point\n"
        "{\n"
        "public:\n"
        "    int x;\n"
        "    int y;\n"
        "    void move()\n"
        "    {\n"
        "        x = x + 1;\n"
        "    }\n"
        "    Point()\n"
        "    {\n"
        "        x = 0;\n"
        "    }\n"
        "}\n"
        "int limit = 10;\n"
        "void main()\n"
        "{\n"
        "    Point p;\n"
        "    p.x = 1;\n"
        "    p.move();\n"
        "}\n";

    const std::string path = test::TempPath("structure.txt");
    test::WriteFile(path, src);
    TScanner sc(path.c_str());
    TParser  parser(&sc, true);

    bool ok = !Throws([&]() { parser.Program(); });
    Check(ok, "structure: valid program is accepted");
    if (!ok)
        return;

    Tree * root = parser.SemTreeRoot();
    Check(root != NULL && root->n != NULL && root->n->type == TYPE_SCOPE,
          "structure: root is the global scope");

    Tree * point = root->FindUp(root, "Point");
    Check(point != NULL && point->n->type == TYPE_CLASS,
          "structure: class Point is in the global scope");

    Tree * limit = root->FindUp(root, "limit");
    Check(limit != NULL && limit->n->type == TYPE_INT && limit->n->line == 15,
          "structure: global variable limit");

    Tree * mainF = root->FindUp(root, "main");
    Check(mainF != NULL && mainF->n->type == TYPE_FUNCT && mainF->n->line == 16,
          "structure: main function");

    if (point == NULL)
        return;

    bool hasX = false, hasY = false, hasMove = false, hasCtor = false;
    bool hasBody = false, bodiesNested = true;
    for (Tree * q = point->Left; q != NULL; q = q->Right) {
        const SemNode * n = q->n;
        if (n == NULL)
            continue;
        hasX    |= n->id == "x"     && n->type == TYPE_INT;
        hasY    |= n->id == "y"     && n->type == TYPE_INT;
        hasMove |= n->id == "move"  && n->type == TYPE_FUNCT;
        hasCtor |= n->id == "Point" && n->type == TYPE_FUNCT;
        if (n->type == TYPE_SCOPE) {
            hasBody = true;
            bodiesNested &= q->Up == point;
        }
    }
    Check(hasX && hasY, "structure: fields are in the class scope");
    Check(hasMove, "structure: method is in the class scope");
    Check(hasCtor, "structure: constructor is in the class scope");
    Check(hasBody && bodiesNested, "structure: method bodies are nested class scopes");
}

} // namespace

int main(int argc, char * argv[]) {
    test::RunCases(test::DataDir(argc, argv) + "/semantic_programs.txt", false);

    DeclarationTests();
    ScopeTests();
    VariableLookupTests();
    ClassMemberTests();
    CompatibilityTests();
    PrintTests();
    StructureTests();

    return test::Summary();
}
