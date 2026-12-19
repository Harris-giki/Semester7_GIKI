// ast.h - syntax tree for the Lab 10 example (Muhammad Haris 2023428)
// the manual says "see the file ast.cpp" but does not print ast.h or ast.cpp,
// so I wrote them. expressions are the same as in Lab 8. new are the
// boolean nodes: relational_expr (a < b) and logical_expr (only && for now).
// a boolean node does not make a value, it makes jumping code:
//     jump(t, f) prints code that goes to label t if the condition is true
//     and to label f if it is false.
#ifndef AST_H
#define AST_H
#include <string>
#include <iostream>
#include <sstream>
#include <cstdlib>

namespace ast {

std::string temp();                 // .t0, .t1, ...
std::string label();                // .L0, .L1, ...
void emit(std::string code);        // print one instruction
void emit_label(std::string l);     // put a label on the next instruction
void flush();                       // print a label that is still waiting

class node {
public:
    virtual ~node() {}
};

class stmt : public node {
public:
    virtual void gen() {}
};

class expr : public node {
public:
    virtual expr* lvalue();
    virtual expr* rvalue() { return this; }
    virtual std::string str() { return "Not implemented"; }
};

class id : public expr {
public:
    std::string lexeme;
    id(std::string name) : lexeme(name) {}
    expr* lvalue() { return this; }
    std::string str() { return lexeme; }
};

class num : public expr {
public:
    int value;
    num(int n) : value(n) {}
    std::string str();
};

class op : public expr {
public:
    std::string _op;
    expr *left, *right;
    op(std::string o, expr* l, expr* r) : _op(o), left(l), right(r) {}
    expr* rvalue();
};

class assign : public expr {
public:
    expr *left, *right;
    assign(expr* l, expr* r) : left(l), right(r) {}
    expr* rvalue();
};

// ---- boolean expressions: translated into jumps ----
class boolean_expr : public node {
public:
    virtual void jump(std::string t, std::string f) = 0;
};

// e1 relop e2:   if e1 relop e2 goto t
//                goto f
class relational_expr : public boolean_expr {
public:
    expr *left, *right;
    std::string relop;
    relational_expr(expr* l, expr* r, std::string op) : left(l), right(r), relop(op) {}
    void jump(std::string t, std::string f);
};

// B1 && B2 (only && is done in the example; || is the exercise)
class logical_expr : public boolean_expr {
public:
    boolean_expr *left, *right;
    std::string _op;
    logical_expr(boolean_expr* l, boolean_expr* r, std::string op) : left(l), right(r), _op(op) {}
    void jump(std::string t, std::string f);
};

// ---- statements ----
class eval : public stmt {
public:
    expr* left;
    eval(expr* e) : left(e) {}
    void gen() { left->rvalue(); }
};

class seq : public stmt {
public:
    stmt *left, *right;
    seq(stmt* l, stmt* r) : left(l), right(r) {}
    void gen();
};

class if_stmt : public stmt {
public:
    boolean_expr* cond;
    stmt* body;
    if_stmt(boolean_expr* e, stmt* s) : cond(e), body(s) {}
    void gen();
};

}
#endif
