#include "defs.h"
#include "Scanner.h"
#include "Parser.h"
#include "SemTree.h"
#include "Interp.h"

// Print an error as "<kind> (line L, column C): <message>".
static void ReportError(const TError & e) {
    printf("%s", e.Kind());
    if (e.line > 0 && e.col > 0)
        printf(" (line %d, column %d)", e.line, e.col);
    else if (e.line > 0)
        printf(" (line %d)", e.line);
    printf(": %s\n", e.message.c_str());
}

// Move the scanner back to the beginning of the module before the next pass.
static void Rewind(TScanner & sc) {
    sc.setPos(0);
    sc.setLine(1);
}

// Pass 1: scan the whole module; the scanner throws on the first lexical error.
static void LexicalAnalysis(TScanner & sc) {
    LEX lex;
    while (sc.Scanner(lex) != T_END)
        ;
    printf("Lexical analysis: no errors\n");
}

// Pass 2: parse without semantic checks.
static void SyntaxAnalysis(TScanner & sc) {
    TParser parser(&sc, false);
    parser.Program();
    printf("Syntax analysis: no errors\n");
}

// Pass 3: parse with context condition checks and print the semantic tree.
static void SemanticAnalysis(TScanner & sc) {
    TParser parser(&sc, true);
    parser.Program();
    printf("Semantic analysis: no errors\n\n");
    parser.SemTreeRoot()->Print();
}

// Pass 4: interpret the program, tracing every assignment.
static void Interpretation(TScanner & sc, bool treeTrace) {
    printf("\nInterpretation:\n");
    TParser parser(&sc, true, true, treeTrace);
    parser.Program();
    printf("Interpretation finished: no errors\n");
}

static void Usage(const char * prog) {
    printf("Usage: %s [-t|--tree] <source-file>\n"
           "  -t, --tree   print the semantic tree on every block entry and exit\n",
           prog);
}

int main(int argc, char * argv[]) {
    const char * fileName  = NULL;
    bool         treeTrace = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-t") == 0 || strcmp(argv[i], "--tree") == 0) {
            treeTrace = true;
        }
        else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            Usage(argv[0]);
            return 0;
        }
        else {
            fileName = argv[i];
        }
    }
    if (fileName == NULL) {
        Usage(argv[0]);
        return 2;
    }

    try {
        TScanner sc(fileName);

        LexicalAnalysis(sc);
        Rewind(sc);
        SyntaxAnalysis(sc);
        Rewind(sc);
        SemanticAnalysis(sc);
        Rewind(sc);
        Interpretation(sc, treeTrace);
    }
    catch (const TError & e) {
        ReportError(e);
        return 1;
    }
    return 0;
}
