// ast.cpp - code generation for the Lab 10 example (Muhammad Haris 2023428)
#include "ast.h"
using namespace std;

namespace ast {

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

// a label is not printed on its own line. it waits and is printed in front
// of the next instruction, like ".L2:if c < d goto .L0" in the manual.
static string pending = "";

void emit(string code) {
    if (pending != "") {
        cout << pending << ":";
        pending = "";
    }
    cout << code << "\n";
}

void emit_label(string l) {
    if (pending != "")              // two labels in a row: first one alone
        cout << pending << ":\n";
    pending = l;
}

void flush() {
    if (pending != "")
        cout << pending << ":\n";
    pending = "";
}

expr* expr::lvalue() {
    cerr << "Error: invalid lvalue\n";
    exit(1);
}

string num::str() {
    stringstream t;
    t << value;
    return t.str();
}

expr* op::rvalue() {
    expr* l = left->rvalue();
    expr* r = right->rvalue();
    string t = temp();
    emit(t + "=" + l->str() + _op + r->str());
    return new id(t);
}

expr* assign::rvalue() {
    expr* l = left->lvalue();
    expr* r = right->rvalue();
    emit(l->str() + "=" + r->str());
    return r;
}

void relational_expr::jump(string t, string f) {
    expr* l = left->rvalue();
    expr* r = right->rvalue();
    emit("if " + l->str() + " " + relop + " " + r->str() + " goto " + t);
    emit("goto " + f);
}

// B1 && B2: if B1 is false the whole thing is false, so B1 jumps to f.
// if B1 is true we still have to test B2, so B1 jumps to a new label
// put just before the code of B2.
void logical_expr::jump(string t, string f) {
    if (_op == "&&") {
        string mid = label();
        left->jump(mid, f);
        emit_label(mid);
        right->jump(t, f);
    } else {
        cerr << "Error: operator " << _op << " is not supported\n";
        exit(1);
    }
}

void seq::gen() {
    if (left) left->gen();
    if (right) right->gen();
}

// if (B) S:      B.jump(t, f)
//            t:  S
//            f:
void if_stmt::gen() {
    string t = label();
    string f = label();
    cond->jump(t, f);
    emit_label(t);
    body->gen();
    emit_label(f);
}

}
