#pragma once

#include "defs.h"
#include "SemTree.h"
#include <string>

// Interpreter primitives: expression evaluation, type conversion,
// assignments and their trace output.
class TInterpreter {
public:
    // Stream for trace and warning output (stdout by default, NULL disables it).
    static FILE * out;
    static void SetOutput(FILE * f) { out = f; }

    // Print a warning about an implicit type conversion.
    static void Warn(const std::string & msg, int line, int col);

    // Convert a value to type `to` (int, float and bool convert to each other).
    static Value Convert(const Value & v, DATA_TYPE to, int line, int col);

    // Binary arithmetic: + - * / %
    static Value Arith(const std::string & op, const Value & a, const Value & b,
                       int line, int col);

    // Comparison: < <= > >= == !=
    static Value Compare(const std::string & op, const Value & a, const Value & b,
                         int line, int col);

    // Logical: && ||
    static Value Logic(const std::string & op, const Value & a, const Value & b,
                       int line, int col);

    // Unary: + - !
    static Value Unary(const std::string & op, const Value & a, int line, int col);

    // Trace line for an assignment.
    static void TraceAssign(const std::string & name, const std::string & value,
                            const std::string & type, int line, int col,
                            const char * scope);

    // Trace line for a field copied during object assignment.
    static void TraceCopy(const std::string & dst, const std::string & src,
                          const std::string & value, const std::string & type,
                          int line, int col, const char * scope);

    // Store a value into a variable (with conversion and tracing).
    static void Assign(SemNode * var, const Value & v, int line, int col,
                       const char * scope);

    // Read a variable; fails if it has no value yet.
    static Value Load(const SemNode * var, int line, int col);

    // Read a field of an object; fails if it has no value yet.
    static Value LoadField(TObject * obj, const SemNode * field,
                           int line, int col);

    // Store a value into a field of an object (with conversion and tracing).
    // `name` is the full path used in the trace, e.g. "p.x".
    static void AssignField(TObject * obj, const SemNode * field,
                            const Value & v, int line, int col,
                            const char * scope, const std::string & name);
};
