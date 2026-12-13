// ast.cpp for the Lab 8 exercises - same as example/ast.cpp plus while and do-while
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

expr* expr::lvalue() {
    cerr << "Error: invalid lvalue\n";
    exit(1);
}

string num::str() {
    stringstream t;
    t << value;
    return t.str();
}

// the temporary is made before the operands are translated, so the outer
// operator gets the lower number: a+b+c gives .t1=a+b and .t0=.t1+c,
// the same as the output in the manual
expr* op::rvalue() {
    string t = temp();
    expr* l = left->rvalue();
    expr* r = right->rvalue();
    cout << t << "=" << l->str() << _op << r->str() << "\n";
    return new id(t);
}

expr* assign::rvalue() {
    expr* l = left->lvalue();
    expr* r = right->rvalue();
    cout << l->str() << "=" << r->str() << "\n";
    return r;
}

// Seq -> Seq S builds seq(seq(...), S). the first one has left == NULL
// because Seq -> empty gives NULL, so left is checked too
void seq::gen() {
    if (left) left->gen();
    if (right) right->gen();
}

void if_stmt::gen() {
    expr* e = cond->rvalue();
    cout << "ifFalse " << e->str() << " goto " << l << "\n";
    body->gen();
    cout << l << ":\n";
}

// the condition is translated after the begin label, so it is computed
// again every time the loop goes round
void while_stmt::gen() {
    cout << begin << ":\n";
    expr* e = cond->rvalue();
    cout << "ifFalse " << e->str() << " goto " << after << "\n";
    body->gen();
    cout << "goto " << begin << "\n";
    cout << after << ":\n";
}

void do_stmt::gen() {
    cout << begin << ":\n";
    body->gen();
    expr* e = cond->rvalue();
    cout << "if " << e->str() << " goto " << begin << "\n";
}

}
