#include "Interp.h"
#include <limits.h>

FILE * TInterpreter::out = stdout;

static const Value & NeedValue(const Value & v, int line, int col) {
    if (!v.has)
        throw TRunError("expression value is not computed", line, col);
    return v;
}

static bool IsNumber(const Value & v) {
    return v.type == TYPE_INT || v.type == TYPE_FLOAT;
}

// Numeric value widened to double for mixed int/float operations.
static double AsDouble(const Value & v) {
    return v.type == TYPE_INT ? (double)v.i : (double)v.f;
}

// Warn when exactly one operand of a binary operation is promoted to float.
static void WarnPromotion(const Value & a, const Value & b, int line, int col) {
    if (a.type == TYPE_INT && b.type == TYPE_FLOAT)
        TInterpreter::Warn("implicit conversion of left operand from int to float", line, col);
    else if (a.type == TYPE_FLOAT && b.type == TYPE_INT)
        TInterpreter::Warn("implicit conversion of right operand from int to float", line, col);
}

void TInterpreter::Warn(const std::string & msg, int line, int col) {
    if (out != NULL)
        fprintf(out, "Warning: %s (line %d, column %d)\n", msg.c_str(), line, col);
}

// int and float convert to each other; bool converts to and from numbers as in C++.
Value TInterpreter::Convert(const Value & v, DATA_TYPE to, int line, int col) {
    if (!v.has || v.type == to)
        return v;

    if (v.type == TYPE_INT && to == TYPE_FLOAT) {
        Warn("implicit conversion from int to float", line, col);
        return Value::Float((float)v.i);
    }
    if (v.type == TYPE_FLOAT && to == TYPE_INT) {
        Warn("value " + ValueToString(v) + " is truncated when converted to int",
             line, col);
        return Value::Int((int)v.f);
    }
    if (v.type == TYPE_BOOL && to == TYPE_INT) {
        Warn("implicit conversion from bool to int", line, col);
        return Value::Int(v.b ? 1 : 0);
    }
    if (v.type == TYPE_BOOL && to == TYPE_FLOAT) {
        Warn("implicit conversion from bool to float", line, col);
        return Value::Float(v.b ? 1.0f : 0.0f);
    }
    if (v.type == TYPE_INT && to == TYPE_BOOL) {
        Warn("implicit conversion from int to bool", line, col);
        return Value::Bool(v.i != 0);
    }
    if (v.type == TYPE_FLOAT && to == TYPE_BOOL) {
        Warn("implicit conversion from float to bool", line, col);
        return Value::Bool(v.f != 0.0f);
    }
    throw TRunError("invalid value conversion", line, col);
}

Value TInterpreter::Arith(const std::string & op, const Value & a,
                          const Value & b, int line, int col) {
    NeedValue(a, line, col);
    NeedValue(b, line, col);

    if (!IsNumber(a) || !IsNumber(b))
        throw TRunError("arithmetic operation on a non-numeric value", line, col);

    if (op == "%") {
        if (a.type != TYPE_INT || b.type != TYPE_INT)
            throw TRunError("operator \"%\" requires integer operands", line, col);
        if (b.i == 0)
            throw TRunError("modulo by zero", line, col);
        if (a.i == INT_MIN && b.i == -1)
            return Value::Int(0);
        return Value::Int(a.i % b.i);
    }

    if (a.type == TYPE_INT && b.type == TYPE_INT) {
        // + - * are computed on unsigned values: overflow wraps modulo 2^32
        // instead of being undefined behaviour.
        unsigned ua = (unsigned)a.i, ub = (unsigned)b.i;
        if (op == "+") return Value::Int((int)(ua + ub));
        if (op == "-") return Value::Int((int)(ua - ub));
        if (op == "*") return Value::Int((int)(ua * ub));
        if (op == "/") {
            if (b.i == 0)
                throw TRunError("division by zero", line, col);
            if (a.i == INT_MIN && b.i == -1)
                throw TRunError("integer overflow in division", line, col);
            return Value::Int(a.i / b.i);
        }
    }
    else {
        WarnPromotion(a, b, line, col);
        double x = AsDouble(a);
        double y = AsDouble(b);
        if (op == "+") return Value::Float((float)(x + y));
        if (op == "-") return Value::Float((float)(x - y));
        if (op == "*") return Value::Float((float)(x * y));
        if (op == "/") {
            if (y == 0.0)
                throw TRunError("division by zero", line, col);
            return Value::Float((float)(x / y));
        }
    }
    throw TRunError("unknown arithmetic operator \"" + op + "\"", line, col);
}

Value TInterpreter::Compare(const std::string & op, const Value & a,
                            const Value & b, int line, int col) {
    NeedValue(a, line, col);
    NeedValue(b, line, col);

    // Booleans are only compared with booleans, and only for (in)equality.
    if (a.type == TYPE_BOOL || b.type == TYPE_BOOL) {
        if (a.type != TYPE_BOOL || b.type != TYPE_BOOL)
            throw TRunError("cannot compare a boolean with a number", line, col);
        if (op == "==") return Value::Bool(a.b == b.b);
        if (op == "!=") return Value::Bool(a.b != b.b);
        throw TRunError("operator \"" + op + "\" is not defined for bool", line, col);
    }
    if (a.type == TYPE_OBJECT || b.type == TYPE_OBJECT)
        throw TRunError("comparing objects is not supported", line, col);
    if (!IsNumber(a) || !IsNumber(b))
        throw TRunError("comparison of non-numeric values", line, col);

    WarnPromotion(a, b, line, col);
    double x = AsDouble(a);
    double y = AsDouble(b);
    if (op == "<")  return Value::Bool(x <  y);
    if (op == "<=") return Value::Bool(x <= y);
    if (op == ">")  return Value::Bool(x >  y);
    if (op == ">=") return Value::Bool(x >= y);
    if (op == "==") return Value::Bool(x == y);
    if (op == "!=") return Value::Bool(x != y);
    throw TRunError("unknown comparison operator \"" + op + "\"", line, col);
}

Value TInterpreter::Logic(const std::string & op, const Value & a,
                          const Value & b, int line, int col) {
    NeedValue(a, line, col);
    NeedValue(b, line, col);
    if (a.type != TYPE_BOOL || b.type != TYPE_BOOL)
        throw TRunError("logical operation on a non-boolean value", line, col);
    if (op == "&&") return Value::Bool(a.b && b.b);
    if (op == "||") return Value::Bool(a.b || b.b);
    throw TRunError("unknown logical operator \"" + op + "\"", line, col);
}

Value TInterpreter::Unary(const std::string & op, const Value & a,
                          int line, int col) {
    NeedValue(a, line, col);
    if (op == "!") {
        if (a.type != TYPE_BOOL)
            throw TRunError("logical negation requires a bool operand", line, col);
        return Value::Bool(!a.b);
    }
    if (!IsNumber(a))
        throw TRunError("unary operation on a non-numeric value", line, col);
    if (op == "+")
        return a;
    if (op == "-")
        return a.type == TYPE_INT ? Value::Int((int)(0u - (unsigned)a.i))
                                  : Value::Float(-a.f);
    throw TRunError("unknown unary operator \"" + op + "\"", line, col);
}

void TInterpreter::TraceAssign(const std::string & name, const std::string & value,
                               const std::string & type, int line, int col,
                               const char * scope) {
    if (out != NULL)
        fprintf(out, "DEBUG: [%s] (line %d:%d) Assign: %s = %s (%s)\n",
                scope ? scope : "?", line, col, name.c_str(), value.c_str(),
                type.c_str());
}

void TInterpreter::TraceCopy(const std::string & dst, const std::string & src,
                             const std::string & value, const std::string & type,
                             int line, int col, const char * scope) {
    if (out != NULL)
        fprintf(out, "DEBUG: [%s] (line %d:%d) Copy: %s = %s, value %s (%s)\n",
                scope ? scope : "?", line, col, dst.c_str(), src.c_str(),
                value.c_str(), type.c_str());
}

static bool HoldsValue(DATA_TYPE t) {
    return t == TYPE_INT || t == TYPE_FLOAT || t == TYPE_BOOL || t == TYPE_OBJECT;
}

void TInterpreter::Assign(SemNode * var, const Value & v, int line, int col,
                          const char * scope) {
    if (var == NULL)
        throw TRunError("no variable entry for assignment", line, col);
    if (!HoldsValue(var->type))
        throw TRunError("entry of this kind cannot hold a value", line, col);

    var->val = Convert(v, var->type, line, col);
    TraceAssign(var->id, ValueToString(var->val), TypeName(var->val.type),
                line, col, scope);
}

Value TInterpreter::Load(const SemNode * var, int line, int col) {
    if (var == NULL)
        throw TRunError("no variable entry", line, col);
    if (!HoldsValue(var->type))
        throw TRunError("entry of this kind cannot hold a value", line, col);
    if (!var->val.has)
        throw TRunError("variable \"" + var->id + "\" is not initialized", line, col);
    return var->val;
}

Value TInterpreter::LoadField(TObject * obj, const SemNode * field,
                              int line, int col) {
    if (obj == NULL)
        throw TRunError("field access on an object that does not exist", line, col);

    Value * v = obj->Find(field);
    if (v == NULL)
        throw TRunError("object of class \"" + obj->clsName +
                        "\" has no field \"" + field->id + "\"", line, col);
    if (!v->has)
        throw TRunError("field \"" + field->id + "\" of an object of class \"" +
                        obj->clsName + "\" is not initialized", line, col);
    return *v;
}

void TInterpreter::AssignField(TObject * obj, const SemNode * field,
                               const Value & v, int line, int col,
                               const char * scope, const std::string & name) {
    if (obj == NULL)
        throw TRunError("assignment to a field of an object that does not exist",
                        line, col);

    Value * f = obj->Find(field);
    if (f == NULL)
        throw TRunError("object of class \"" + obj->clsName +
                        "\" has no field \"" + field->id + "\"", line, col);

    *f = Convert(v, field->type, line, col);
    TraceAssign(name, ValueToString(*f), TypeName(field->type), line, col, scope);
}
