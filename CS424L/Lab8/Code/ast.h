// ast.h for the Lab 8 exercises - Muhammad Haris 2023428
// same as example/ast.h, plus (for exercise 2):
//   - while_stmt and do_stmt, the same code shape as in Lab 5
// exercise 1 needs no change here: op keeps the operator as a string,
// so - and / work the same way as + and *.
#ifndef AST_H
#define AST_H
#include <string>
#include <iostream>
#include <sstream>
#include <cstdlib>

namespace ast {

std::string temp();     // new temporary: .t0, .t1, ...
std::string label();    // new label:     .L0, .L1, ...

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
    virtual expr* lvalue();             // only an id can be assigned to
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

// binary operator: + - * /
class op : public expr {
public:
    std::string _op;
    expr *left, *right;
    op(std::string o, expr* l, expr* r) : _op(o), left(l), right(r) {}
    expr* rvalue();                     // prints the code, returns the temporary
};

class assign : public expr {
public:
    expr *left, *right;
    assign(expr* l, expr* r) : left(l), right(r) {}
    expr* rvalue();
};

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
    expr* cond;
    stmt* body;
    std::string l;
    if_stmt(expr* e, stmt* s) : cond(e), body(s) { l = label(); }
    void gen();
};

// while (e) s        begin:  ifFalse e goto after;  s;  goto begin;  after:
class while_stmt : public stmt {
public:
    expr* cond;
    stmt* body;
    std::string begin, after;
    while_stmt(expr* e, stmt* s) : cond(e), body(s) { begin = label(); after = label(); }
    void gen();
};

// do s while (e);    begin:  s;  if e goto begin
class do_stmt : public stmt {
public:
    stmt* body;
    expr* cond;
    std::string begin;
    do_stmt(stmt* s, expr* e) : body(s), cond(e) { begin = label(); }
    void gen();
};

}
#endif
