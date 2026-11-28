// Syntax analyzer tests: every program is parsed without semantic checks and must be
// either accepted or rejected with a syntax error.
#include "test_framework.h"

namespace {

struct SyntaxCase {
    const char * name;
    const char * src;
    bool         valid;
};

const SyntaxCase kCases[] = {
    // Program and top-level declarations

    {"empty program", "", true},
    {"only whitespace and newlines", "  \n\t \n  ", true},
    {"only a single-line comment", "// comment\n", true},
    {"only a multi-line comment",
        R"src(/* a
        b */)src", true},
    {"comments between tokens", "void/*x*/main/**/(){}", true},

    {"main with an empty body",
        R"src(void main()
        {
        })src", true},
    {"main with extra spaces", "void main ( ) { }", true},
    {"declaration before main",
        R"src(int a;
        void main()
        {
        })src", true},
    {"declaration after main",
        R"src(void main()
        {
        }
        int a;)src", true},
    {"class, variable and main",
        R"src(class A
        {
        }
        int x;
        void main()
        {
        })src", true},
    {"two main functions (allowed by the grammar)",
        R"src(void main()
        {
        }
        void main()
        {
        })src", true},

    {"int declaration with initializer", "int a = 5;", true},
    {"float declaration", "float f = 3.14;", true},
    {"bool declaration with true", "bool b = true;", true},
    {"bool declaration with false", "bool b = false;", true},
    {"class name as a type", "MyClass x;", true},
    {"list of variables", "int a, b = 2, c;", true},
    {"declaration without initializer", "int a;", true},

    // Classes

    {"empty class",
        R"src(class A
        {
        })src", true},
    {"class on one line", "class A { }", true},
    {"public field",
        R"src(class A
        {
        public:
            int x;
        })src", true},
    {"private field",
        R"src(class A
        {
        private:
            float y;
        })src", true},
    {"field without access specifier",
        R"src(class A
        {
            int x;
        })src", true},
    {"access specifier only",
        R"src(class A
        {
        public:
        })src", true},
    {"two access specifiers",
        R"src(class A
        {
        public:
            int x;
        private:
            int y;
        })src", true},
    {"void method",
        R"src(class A
        {
        public:
            void foo()
            {
            }
        })src", true},
    {"constructor",
        R"src(class A
        {
        public:
            A()
            {
            }
        })src", true},
    {"destructor",
        R"src(class A
        {
        public:
            ~A()
            {
            }
        })src", true},
    {"all kinds of class members",
        R"src(class A
        {
        public:
            int x;
            void m()
            {
            }
            A()
            {
            }
            ~A()
            {
            }
        private:
            bool b;
        })src", true},
    {"field of a class type",
        R"src(class A
        {
            MyType x;
        })src", true},
    {"several fields in one declaration",
        R"src(class A
        {
        public:
            int x, y, z;
        })src", true},
    {"field with initializer",
        R"src(class A
        {
        public:
            int x = 1 + 2;
        })src", true},

    // Blocks

    {"empty statement",
        R"src(void main()
        {
            ;
        })src", true},
    {"several empty statements",
        R"src(void main()
        {
            ;;;;
        })src", true},
    {"nested block",
        R"src(void main()
        {
            {
            }
        })src", true},
    {"sibling blocks",
        R"src(void main()
        {
            {
            }
            {
                ;
            }
        })src", true},
    {"declaration inside a block",
        R"src(void main()
        {
            int a;
            a = 5;
        })src", true},
    {"declarations before and after statements",
        R"src(void main()
        {
            int a;
            a = 1;
            int b;
            b = 2;
        })src", true},
    {"local variable of a class type",
        R"src(void main()
        {
            A a;
            a.x = 1;
        })src", true},

    // Statements

    {"assignment",
        R"src(void main()
        {
            a = 1;
        })src", true},
    {"assignment to a field",
        R"src(void main()
        {
            a.b.c = 5;
        })src", true},
    {"method call",
        R"src(void main()
        {
            a.foo();
        })src", true},
    {"method call on a field",
        R"src(void main()
        {
            a.b.foo();
        })src", true},
    {"if without else",
        R"src(void main()
        {
            if (true)
                ;
        })src", true},
    {"if with else",
        R"src(void main()
        {
            if (true)
                ;
            else
                ;
        })src", true},
    {"if with blocks",
        R"src(void main()
        {
            if (true)
            {
            }
            else
            {
                ;
            }
        })src", true},
    {"nested if",
        R"src(void main()
        {
            if (true)
                if (false)
                    ;
                else
                    ;
            else
                ;
        })src", true},
    {"else if",
        R"src(void main()
        {
            if (a)
                ;
            else if (b)
                ;
        })src", true},
    {"field in a condition",
        R"src(void main()
        {
            if (a.b)
                x = 1;
        })src", true},
    {"if with a block containing a declaration",
        R"src(void main()
        {
            if (a < 3)
            {
                int b;
                b = a;
            }
            else
                a = 0;
        })src", true},
    {"nested if and else",
        R"src(void main()
        {
            if (a)
                if (b)
                    c = 1;
                else
                    c = 2;
            else
                c = 3;
        })src", true},

    // Expressions

    {"arithmetic", "int a = 1 + 2 * 3 - 4 / 2 % 3;", true},
    {"parentheses", "int a = (1 + 2) * (3 - 4);", true},
    {"nested parentheses", "int a = ((1));", true},
    {"unary minus", "int a = -1;", true},
    {"unary plus", "int a = +5;", true},
    {"logical not", "bool b = !true;", true},
    {"double negation is not supported (unary operators do not nest)",
        "bool b = !!true;", false},
    {"logical operators", "bool b = true && false || !true;", true},
    {"comparison", "bool b = 1 < 2;", true},
    {"chain of comparisons", "bool b = 1 < 2 && 3 >= 4 || 5 == 6;", true},
    {"equality and inequality", "bool b = a == b || c != d;", true},
    {"field chain in an expression", "int a = b.c.d.e;", true},
    {"unary minus before parentheses", "int a = -(1 + 2);", true},
    {"unary operator before an expression", "int a = -(a + b);", true},
    {"real constant .5", "float f = .5;", true},
    {"real constant 5.", "float f = 5.;", true},
    {"real constants in an expression", "float f = .5 + 5.;", true},
    {"operator precedence", "int a = 1 + 2 * 3 == 7 && true || false;", true},
    {"field as an operand",
        R"src(void main()
        {
            int a;
            b.c = a + 1;
        })src", true},
    {"precedence of comparisons",
        "bool b = 1 <= 2 && 3 < 4 || 5 > 6 && 7 <= 8;", true},

    // Syntax errors

    {"missing ; after a declaration", "int a", false},
    {"missing variable name", "int ;", false},
    {"missing name and ; after a type", "int;", false},
    {"main without a body", "void main()", false},
    {"unclosed block",
        R"src(void main()
        {
        )src", false},
    {"extra closing brace",
        R"src(void main()
        {
        }
        })src", false},
    {"if without a body",
        R"src(void main()
        {
            if (true)
        })src", false},
    {"if without parentheses",
        R"src(void main()
        {
            if true
                ;
        })src", false},
    {"if without a condition",
        R"src(void main()
        {
            if ()
                ;
        })src", false},
    {"if with an unclosed parenthesis",
        R"src(void main()
        {
            if (1
                ;
        })src", false},
    {"else without a statement",
        R"src(void main()
        {
            if (true)
                ;
            else
        })src", false},
    {"else without if",
        R"src(void main()
        {
            else
                ;
        })src", false},
    {"class without a name",
        R"src(class
        {
        })src", false},
    {"class without a body",
        R"src(class A
        {)src", false},
    {"class without a closing brace",
        R"src(class A
        {
            int x;
        )src", false},
    {"extra brace after a class",
        R"src(class A
        {
        public:
            int x;
        }
        })src", false},
    {"access specifier without :",
        R"src(class A
        {
        public
            int x;
        })src", false},
    {"field without ;",
        R"src(class A
        {
            int x
        })src", false},
    {"method without a body",
        R"src(class A
        {
            void foo();
        })src", false},
    {"method with parameters is not supported",
        R"src(class A
        {
            void foo(int x)
            {
            }
        })src", false},
    {"destructor at top level",
        R"src(~A()
        {
        })src", false},
    {"expression instead of a top-level declaration", "a = 5;", false},
    {"missing ; after a local declaration",
        R"src(void main()
        {
            int x
        })src", false},
    {"expression as a statement",
        R"src(void main()
        {
            1 + 2;
        })src", false},
    {"name as a statement",
        R"src(void main()
        {
            a;
        })src", false},
    {"field as a statement",
        R"src(void main()
        {
            a.b;
        })src", false},
    {"trailing comma in a declaration list",
        R"src(void main()
        {
            int a = 1,;
        })src", false},
    {"missing comma between variables",
        R"src(void main()
        {
            int a b;
        })src", false},
    {"missing ; after an assignment",
        R"src(void main()
        {
            a = 1
        })src", false},
    {"missing expression after =", "int a = ;", false},
    {"incomplete expression", "int a = 1 + ;", false},
    {"two constants in a row", "int a = 1 2;", false},
    {"double unary minus", "int a = --1;", false},
    {"minus followed by negation", "bool b = -!true;", false},
    {"unclosed parenthesis in an expression", "int a = (1 + 2;", false},
    {"constant instead of a variable name", "int 123;", false},
    {"main without ()", "void main{}", false},
    {"method call with arguments",
        R"src(void main()
        {
            a.b(1);
        })src", false},
    {"method call without ;",
        R"src(void main()
        {
            a.b()
        })src", false},
    {"method call without a method name",
        R"src(void main()
        {
            a.();
        })src", false},
    {"member access after a call",
        R"src(void main()
        {
            a.b().c();
        })src", false},
    {"unclosed if condition",
        R"src(void main()
        {
            if (a b = 1;
        })src", false},
};

} // namespace

int main() {
    for (size_t i = 0; i < sizeof(kCases) / sizeof(kCases[0]); i++) {
        const SyntaxCase & c = kCases[i];
        test::Outcome r = test::Compile(c.src, false, false);

        // A rejected program must be rejected by the parser, not by the scanner.
        bool good = c.valid ? r.ok : (!r.ok && r.kind == test::ERR_SYN);
        if (test::Check(good, c.name))
            continue;

        printf("       program: <<<%s>>>\n", c.src);
        printf("       expected: %s\n", c.valid ? "accepted" : "syntax error");
        if (r.ok)
            printf("       got: accepted\n");
        else
            printf("       got: %s at %d:%d: %s\n", test::KindName(r.kind),
                   r.error.line, r.error.col, r.error.message.c_str());
    }
    return test::Summary();
}
