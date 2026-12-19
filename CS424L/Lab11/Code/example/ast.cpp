// ast.cpp - type checking, coercion and code generation (Lab 11 example)
#include "ast.h"
using namespace std;

extern int tok_line;                // line of the last token, from the lexer

namespace ast {

string type_name(type t) {
    return t == INT_T ? "int" : "float";
}

// only int -> float is allowed, float -> int is an error
bool can_coerce(type from, type to) {
    return from == to
        || (from == INT_T && to == FLOAT_T);
}

type wider(type a, type b) {
    return a > b ? a : b;
}

int errors = 0;
void error(string msg) {
    cout << "type error on line " << tok_line << ": " << msg << "\n";
    errors++;
}

static map<string, type> symbols;

void declare(string name, type t) {
    if (symbols.count(name))
        error(name + " is already declared");
    else
        symbols[name] = t;
}

type lookup(string name) {
    if (!symbols.count(name)) {
        error(name + " is not declared");
        symbols[name] = INT_T;      // so the same error is not printed again
    }
    return symbols[name];
}

int t_idx = 0;
string temp() {
    stringstream ss;
    ss << ".t" << t_idx++;
    return ss.str();
}

int l_idx = 0;
string label() {
    stringstream ss;
    ss << ".L" << l_idx++;
    return ss.str();
}

static string pending = "";
void emit(string code) {
    if (pending != "") {
        cout << pending << ":";
        pending = "";
    }
    cout << code << "\n";
}
void emit_label(string l) {
    if (pending != "")
        cout << pending << ":\n";
    pending = l;
}
void flush() {
    if (pending != "")
        cout << pending << ":\n";
    pending = "";
}

// the conversion function has the name of the new type: float(b), int(x)
expr* convert(expr* e, type to) {
    if (e->t == to)
        return e;
    string t = temp();
    emit(t + "=" + type_name(to) + "(" + e->str() + ")");
    return new id(t, to);
}

op::op(string o, expr* l, expr* r) : expr(wider(l->t, r->t)), _op(o), left(l), right(r) {}

// both operands are converted to the type of the result before the operation
expr* op::rvalue() {
    expr* l = convert(left->rvalue(), t);
    expr* r = convert(right->rvalue(), t);
    string tmp = temp();
    emit(tmp + "=" + l->str() + _op + r->str());
    return new id(tmp, t);
}

relational_expr::relational_expr(expr* l, expr* r, string op) : left(l), right(r), relop(op) {
    t = wider(l->t, r->t);
}

void relational_expr::jump(string tl, string fl) {
    expr* l = convert(left->rvalue(), t);
    expr* r = convert(right->rvalue(), t);
    emit("if " + l->str() + " " + relop + " " + r->str() + " goto " + tl);
    emit("goto " + fl);
}

void logical_expr::jump(string t, string f) {
    string mid = label();
    if (_op == "&&")
        left->jump(mid, f);
    else
        left->jump(t, mid);
    emit_label(mid);
    right->jump(t, f);
}

assign::assign(id* l, expr* r) : left(l), right(r) {
    if (!can_coerce(r->t, l->t))
        error("cannot assign " + type_name(r->t) + " to " + type_name(l->t) + " " + l->lexeme);
}

void assign::gen() {
    expr* r = right->rvalue();
    if (r->t != left->t)            // coerce in the assignment: a=float(.t0)
        emit(left->str() + "=" + type_name(left->t) + "(" + r->str() + ")");
    else
        emit(left->str() + "=" + r->str());
}

void seq::gen() {
    if (left) left->gen();
    if (right) right->gen();
}

void if_stmt::gen() {
    string t = label();
    string f = label();
    cond->jump(t, f);
    emit_label(t);
    body->gen();
    emit_label(f);
}

}
