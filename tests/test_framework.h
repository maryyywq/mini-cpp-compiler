// Minimal test harness shared by the test programs.
//
// Besides check/report helpers it provides:
//   * Compile()   - run the scanner/parser/interpreter on a source string;
//   * LoadCases() - read test programs from a data file (format below);
//   * RunCases()  - run loaded programs and compare with the expectations.
//
// Data file format. Every test starts with a header line and ends with `// END`;
// the program lines in between are numbered from 1. Other lines are ignored.
//
//   // TEST: <name> | accept
//   // TEST: <name> | values: a=1, f=2.5, ok=true
//   // TEST: <name> | error | <LEX|SYN|SEM|RUN> | <line> | <column> | <message part>
//
// `values` lists the final value of every variable assigned during execution.
// In an `error` header, line or column 0 and an empty message part are not checked.
#pragma once

#include "defs.h"
#include "Scanner.h"
#include "Parser.h"
#include "SemTree.h"
#include "Interp.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

namespace test {

// ---------------------------------------------------------------------------
// Reporting
// ---------------------------------------------------------------------------

struct Stats {
    int passed;
    int failed;
};

inline Stats & GetStats() {
    static Stats s = { 0, 0 };
    return s;
}

inline bool Check(bool cond, const std::string & name) {
    if (cond) {
        GetStats().passed++;
        printf("[OK]   %s\n", name.c_str());
    }
    else {
        GetStats().failed++;
        printf("[FAIL] %s\n", name.c_str());
    }
    return cond;
}

// Print the totals and return the process exit code.
inline int Summary() {
    const Stats & s = GetStats();
    printf("\nTotal: %d of %d tests passed", s.passed, s.passed + s.failed);
    if (s.failed)
        printf(", %d failed", s.failed);
    printf("\n");
    return s.failed == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------
// Strings and files
// ---------------------------------------------------------------------------

inline std::string Trim(const std::string & s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos)
        return "";
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

inline std::vector<std::string> Split(const std::string & s, char sep) {
    std::vector<std::string> out;
    size_t start = 0;
    while (true) {
        size_t p = s.find(sep, start);
        if (p == std::string::npos) {
            out.push_back(Trim(s.substr(start)));
            return out;
        }
        out.push_back(Trim(s.substr(start, p - start)));
        start = p + 1;
    }
}

inline bool StartsWith(const std::string & s, const std::string & prefix) {
    return s.compare(0, prefix.size(), prefix) == 0;
}

inline bool Contains(const std::string & s, const std::string & what) {
    return s.find(what) != std::string::npos;
}

inline int CountOf(const std::string & text, const std::string & what) {
    int n = 0;
    for (size_t pos = text.find(what); pos != std::string::npos;
         pos = text.find(what, pos + what.size()))
        n++;
    return n;
}

// Path of a scratch file in $TMPDIR (or /tmp).
inline std::string TempPath(const std::string & name) {
    const char * dir = getenv("TMPDIR");
    return std::string(dir ? dir : "/tmp") + "/compiler_test_" + name;
}

inline std::string ReadFile(const std::string & path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    std::string text, line;
    while (std::getline(in, line))
        text += line + "\n";
    return text;
}

inline void WriteFile(const std::string & path, const std::string & text) {
    std::ofstream out(path.c_str(), std::ios::binary | std::ios::trunc);
    out << text;
}

// ---------------------------------------------------------------------------
// Running the compiler
// ---------------------------------------------------------------------------

enum ErrorKind { ERR_ANY = 0, ERR_LEX, ERR_SYN, ERR_SEM, ERR_RUN };

inline const char * KindName(ErrorKind k) {
    switch (k) {
        case ERR_LEX: return "lexical error";
        case ERR_SYN: return "syntax error";
        case ERR_SEM: return "semantic error";
        case ERR_RUN: return "runtime error";
        default:      return "error";
    }
}

inline ErrorKind KindOf(const TError & e) {
    if (dynamic_cast<const TLexError *>(&e)) return ERR_LEX;
    if (dynamic_cast<const TSynError *>(&e)) return ERR_SYN;
    if (dynamic_cast<const TSemError *>(&e)) return ERR_SEM;
    if (dynamic_cast<const TRunError *>(&e)) return ERR_RUN;
    return ERR_ANY;
}

typedef std::vector<std::pair<std::string, std::string> > Values;

struct Outcome {
    bool        ok;      // the program was accepted (and executed)
    ErrorKind   kind;    // kind of the error, if any
    TError      error;   // the error, if any
    std::string trace;   // interpreter output: trace lines and warnings

    Outcome() : ok(true), kind(ERR_ANY), error("", 0, 0) {}
};

// Analyze (and optionally interpret) a program given as a string.
inline Outcome Compile(const std::string & src, bool semantics, bool interpret,
                       bool treeTrace = false) {
    const std::string srcPath   = TempPath("input.txt");
    const std::string tracePath = TempPath("trace.txt");
    WriteFile(srcPath, src);

    Outcome r;
    FILE * trace = fopen(tracePath.c_str(), "w");
    TInterpreter::SetOutput(trace);
    try {
        TScanner sc(srcPath.c_str());
        TParser  parser(&sc, semantics, interpret, treeTrace);
        parser.Program();
    }
    catch (const TError & e) {
        r.ok    = false;
        r.kind  = KindOf(e);
        r.error = e;
    }
    if (trace != NULL)
        fclose(trace);
    TInterpreter::SetOutput(stdout);

    r.trace = ReadFile(tracePath);
    return r;
}

// Final value of every scalar variable, taken from the assignment trace lines
// "... Assign: <name> = <value> (<type>)".
inline Values ValuesFromTrace(const std::string & trace) {
    Values out;
    const std::string key = "Assign: ";
    for (size_t pos = trace.find(key); pos != std::string::npos;
         pos = trace.find(key, pos)) {
        pos += key.size();
        size_t end = trace.find('\n', pos);
        std::string line = trace.substr(pos, end - pos);

        size_t eq = line.find(" = ");
        size_t sp = line.rfind(" (");
        if (eq == std::string::npos || sp == std::string::npos || sp <= eq + 3)
            continue;

        std::string type = line.substr(sp + 2, line.size() - sp - 3);
        if (type != "int" && type != "float" && type != "bool")
            continue;   // object assignment, not a scalar value

        std::string name  = line.substr(0, eq);
        std::string value = line.substr(eq + 3, sp - eq - 3);
        bool found = false;
        for (size_t i = 0; i < out.size(); i++) {
            if (out[i].first == name) {
                out[i].second = value;
                found = true;
            }
        }
        if (!found)
            out.push_back(std::make_pair(name, value));
    }
    return out;
}

// ---------------------------------------------------------------------------
// Data-driven program tests
// ---------------------------------------------------------------------------

struct ProgramCase {
    std::string name;
    std::string src;
    bool        valid;   // the program must be accepted
    bool        checkValues;
    Values      values;  // expected variable values (for `values:` tests)
    ErrorKind   kind;    // expected error kind
    int         line;    // expected error line, 0 - not checked
    int         col;     // expected error column, 0 - not checked
    std::string part;    // expected part of the error message

    ProgramCase() : valid(true), checkValues(false), kind(ERR_ANY), line(0), col(0) {}
};

inline bool ParseHeader(const std::string & header, ProgramCase & c) {
    std::vector<std::string> f = Split(header.substr(std::string("// TEST:").size()), '|');
    if (f.size() < 2)
        return false;
    c.name = f[0];

    if (f[1] == "accept")
        return true;

    if (StartsWith(f[1], "values:")) {
        c.checkValues = true;
        std::vector<std::string> items = Split(f[1].substr(7), ',');
        for (size_t i = 0; i < items.size(); i++) {
            size_t eq = items[i].find('=');
            if (eq == std::string::npos)
                return false;
            c.values.push_back(std::make_pair(Trim(items[i].substr(0, eq)),
                                              Trim(items[i].substr(eq + 1))));
        }
        return true;
    }

    if (f[1] == "error" && f.size() >= 6) {
        c.valid = false;
        if      (f[2] == "LEX") c.kind = ERR_LEX;
        else if (f[2] == "SYN") c.kind = ERR_SYN;
        else if (f[2] == "SEM") c.kind = ERR_SEM;
        else if (f[2] == "RUN") c.kind = ERR_RUN;
        else return false;
        c.line = atoi(f[3].c_str());
        c.col  = atoi(f[4].c_str());
        c.part = f[5];
        return true;
    }
    return false;
}

// Load the programs of a data file; on failure `error` describes the problem.
inline bool LoadCases(const std::string & path, std::vector<ProgramCase> & cases,
                      std::string & error) {
    std::ifstream in(path.c_str());
    if (!in) {
        error = "cannot open " + path;
        return false;
    }

    std::string line;
    ProgramCase cur;
    bool inside = false;
    for (int lineNo = 1; std::getline(in, line); lineNo++) {
        if (!line.empty() && line[line.size() - 1] == '\r')
            line.erase(line.size() - 1);

        if (StartsWith(line, "// TEST:")) {
            if (inside) {
                error = path + ":" + std::to_string(lineNo) + ": missing // END";
                return false;
            }
            cur = ProgramCase();
            if (!ParseHeader(line, cur)) {
                error = path + ":" + std::to_string(lineNo) + ": bad test header";
                return false;
            }
            inside = true;
        }
        else if (StartsWith(line, "// END")) {
            if (inside) {
                // The newline after the last program line is not part of the program.
                if (!cur.src.empty())
                    cur.src.erase(cur.src.size() - 1);
                cases.push_back(cur);
            }
            inside = false;
        }
        else if (inside) {
            cur.src += line + "\n";
        }
    }
    if (inside) {
        error = path + ": last test has no // END";
        return false;
    }
    if (cases.empty()) {
        error = path + ": no tests found";
        return false;
    }
    return true;
}

inline std::string FormatValues(const Values & v) {
    std::string s;
    for (size_t i = 0; i < v.size(); i++)
        s += (i ? ", " : "") + v[i].first + "=" + v[i].second;
    return s;
}

// Same set of name=value pairs, in any order.
inline bool SameValues(const Values & expected, const Values & actual) {
    if (expected.size() != actual.size())
        return false;
    for (size_t i = 0; i < expected.size(); i++) {
        bool found = false;
        for (size_t j = 0; j < actual.size() && !found; j++)
            found = expected[i] == actual[j];
        if (!found)
            return false;
    }
    return true;
}

// Run every program of a data file and report one line per program.
inline void RunCases(const std::string & path, bool interpret) {
    std::vector<ProgramCase> cases;
    std::string loadError;
    if (!LoadCases(path, cases, loadError)) {
        Check(false, "load " + path + " (" + loadError + ")");
        return;
    }

    for (size_t i = 0; i < cases.size(); i++) {
        const ProgramCase & c = cases[i];
        Outcome r = Compile(c.src, true, interpret);
        Values  values = ValuesFromTrace(r.trace);

        bool good = (r.ok == c.valid);
        if (good && r.ok && c.checkValues)
            good = SameValues(c.values, values);
        if (good && !r.ok) {
            good = (c.kind == ERR_ANY || r.kind == c.kind) &&
                   (c.line == 0 || r.error.line == c.line) &&
                   (c.col  == 0 || r.error.col  == c.col) &&
                   Contains(r.error.message, c.part);
        }

        if (Check(good, c.name))
            continue;

        printf("       program: <<<%s>>>\n", c.src.c_str());
        if (c.valid && c.checkValues)
            printf("       expected values: %s\n", FormatValues(c.values).c_str());
        else if (c.valid)
            printf("       expected: accepted\n");
        else
            printf("       expected: %s at %d:%d containing \"%s\"\n",
                   KindName(c.kind), c.line, c.col, c.part.c_str());

        if (r.ok)
            printf("       got: accepted, values: %s\n", FormatValues(values).c_str());
        else
            printf("       got: %s at %d:%d: %s\n", KindName(r.kind),
                   r.error.line, r.error.col, r.error.message.c_str());
    }
}

// Directory with the test data files: argv[1] or tests/data.
inline std::string DataDir(int argc, char * argv[]) {
    return argc > 1 ? argv[1] : "tests/data";
}

} // namespace test
