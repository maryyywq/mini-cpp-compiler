// Interpreter tests:
//   * programs from tests/data/interpreter_programs.txt and tests/data/oop_programs.txt
//     (final variable values and runtime errors);
//   * the assignment trace, implicit conversion warnings and tree trace output.
#include "test_framework.h"

using test::Check;
using test::Contains;
using test::CountOf;

namespace {

std::string Trace(const std::string & src, bool treeTrace = false) {
    return test::Compile(src, true, true, treeTrace).trace;
}

void AssignmentTraceTests() {
    std::string t = Trace(
        "void main()\n"
        "{\n"
        "    int a = 1;\n"
        "    a = a + 1;\n"
        "    if (false)\n"
        "        a = 9;\n"
        "}\n");

    Check(CountOf(t, "DEBUG:") == 2, "trace: two assignment lines");
    Check(Contains(t, "Assign: a = 1 (int)"), "trace: first assignment");
    Check(Contains(t, "Assign: a = 2 (int)"), "trace: second assignment");
    Check(!Contains(t, "a = 9"), "trace: skipped branch is not executed");
    Check(Contains(t, "DEBUG: [main] (line 3:9)"), "trace: scope and position");
}

void ObjectTraceTests() {
    // Two objects of the same class are told apart by their variable names.
    std::string t = Trace(
        "int n = 0;\n"
        "class G\n"
        "{\n"
        "public:\n"
        "    ~G()\n"
        "    {\n"
        "        n = n + 1;\n"
        "    }\n"
        "}\n"
        "G g1, g2;\n"
        "void main()\n"
        "{\n"
        "    int a = 1;\n"
        "}\n");
    Check(Contains(t, "[G g1]") && Contains(t, "[G g2]"),
          "object trace: class and variable name");

    // Object assignment is traced together with every copied field.
    t = Trace(
        "class P\n"
        "{\n"
        "public:\n"
        "    int x;\n"
        "    P()\n"
        "    {\n"
        "        x = 1;\n"
        "    }\n"
        "}\n"
        "void main()\n"
        "{\n"
        "    P a;\n"
        "    P b;\n"
        "    b.x = 7;\n"
        "    a = b;\n"
        "    int v = a.x;\n"
        "}\n");
    Check(Contains(t, "Assign: a = b (P)"), "object trace: object assignment");
    Check(Contains(t, "Copy: a.x = b.x, value 7 (int)"), "object trace: copied fields");

    // A member object is labelled with the path to the field.
    t = Trace(
        "class B\n"
        "{\n"
        "public:\n"
        "    int v;\n"
        "    B()\n"
        "    {\n"
        "        v = 1;\n"
        "    }\n"
        "}\n"
        "class A\n"
        "{\n"
        "public:\n"
        "    B b;\n"
        "}\n"
        "void main()\n"
        "{\n"
        "    A o;\n"
        "    o.b.v = 2;\n"
        "}\n");
    Check(Contains(t, "[B o.b]"), "object trace: path to a member object");
}

void WarningTests() {
    std::string t = Trace("void main()\n{\n    float f = 1;\n}\n");
    Check(Contains(t, "Warning: implicit conversion from int to float"),
          "warning: int converted to float on initialization");
    Check(Contains(t, "(line 3, column 11)"), "warning: line and column are reported");

    t = Trace("void main()\n{\n    int i = 1.5;\n}\n");
    Check(Contains(t, "Warning: value 1.5 is truncated when converted to int"),
          "warning: float truncated to int");

    t = Trace("void main()\n{\n    float g = 1 + 2.5;\n}\n");
    Check(Contains(t, "Warning: implicit conversion of left operand from int to float"),
          "warning: int promoted to float in arithmetic");

    t = Trace("void main()\n{\n    bool b = 1 < 1.5;\n}\n");
    Check(Contains(t, "Warning: implicit conversion of left operand from int to float"),
          "warning: int promoted to float in a comparison");

    t = Trace("void main()\n{\n    int a = 1 + 2;\n    int b = a;\n}\n");
    Check(!Contains(t, "Warning:"), "warning: none without conversions");

    t = Trace("void main()\n{\n    float f = 1.5;\n    float g = f;\n}\n");
    Check(!Contains(t, "Warning:"), "warning: none for float to float");
}

void TreeTraceTests() {
    test::Outcome r = test::Compile(
        "void main()\n"
        "{\n"
        "    int a = 1;\n"
        "    {\n"
        "        int b = 2;\n"
        "        a = a + b;\n"
        "    }\n"
        "    a = a + 3;\n"
        "}\n", true, true, true);
    const std::string & t = r.trace;

    Check(r.ok, "tree trace: program runs");
    Check(CountOf(t, "Before entering block") == 2, "tree trace: two 'before entering'");
    Check(CountOf(t, "On entering block") == 2, "tree trace: two 'on entering'");
    Check(CountOf(t, "Before leaving block") == 2, "tree trace: two 'before leaving'");
    Check(CountOf(t, "After leaving block") == 2, "tree trace: two 'after leaving'");

    // After the inner block is left its entries are removed from the tree.
    size_t last = t.rfind("After leaving block");
    Check(last != std::string::npos && !Contains(t.substr(last), "b : int"),
          "tree trace: block entries are removed on exit");

    // Before the first block is entered there is no scope for it yet.
    size_t firstEnter = t.find("On entering block");
    Check(firstEnter != std::string::npos &&
          !Contains(t.substr(0, firstEnter), "{ block (line 2"),
          "tree trace: the scope does not exist before entering");

    Check(Contains(t, "b : int = 2"), "tree trace: variable values are shown");
    Check(Contains(t, "<-- current scope"), "tree trace: current scope is marked");
}

} // namespace

int main(int argc, char * argv[]) {
    const std::string dir = test::DataDir(argc, argv);
    test::RunCases(dir + "/interpreter_programs.txt", true);
    test::RunCases(dir + "/oop_programs.txt", true);

    AssignmentTraceTests();
    ObjectTraceTests();
    WarningTests();
    TreeTraceTests();

    return test::Summary();
}
