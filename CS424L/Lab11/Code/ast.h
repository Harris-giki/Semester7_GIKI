// ast.h for the Lab 11 exercise - Muhammad Haris 2023428
// same as example/ast.h plus the type bool (exercise 1):
//   - BOOL_T, the constants true and false (bool_const)
//   - bool can be coerced to int or float, int/float can NOT become bool
//     except in an if condition (cond_expr), which must be bool
#ifndef AST_H
#define AST_H
#include <string>
#include <iostream>
#include <sstream>
#include <cstdlib>
#include <map>

namespace ast {

// the order matters: a type can be widened to a type further right
enum type { BOOL_T, INT_T, FLOAT_T };
std::string type_name(type t);
bool can_coerce(type from, type to);    // is the implicit conversion allowed?
type wider(type a, type b);             // the larger of the two types

extern int errors;
void error(std::string msg);            // print a type error with the line
void declare(std::string name, type t); // add a variable to the symbol table
type lookup(std::string name);          // type of a declared variable

std::string temp();
std::string label();
void emit(std::string code);
void emit_label(std::string l);
void flush();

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
    type t;
    expr(type ty) : t(ty) {}
    virtual expr* rvalue() { return this; }
    virtual std::string str() { return "Not implemented"; }
};

// gives e as type "to", printing a conversion like .t3=float(b) if needed
expr* convert(expr* e, type to);

class id : public expr {
public:
    std::string lexeme;
    id(std::string name, type ty) : expr(ty), lexeme(name) {}
    std::string str() { return lexeme; }
};

class num : public expr {           // int constant
public:
    std::string text;
    num(std::string s) : expr(INT_T), text(s) {}
    std::string str() { return text; }
};

class fnum : public expr {          // float constant like 2.5
public:
    std::string text;
    fnum(std::string s) : expr(FLOAT_T), text(s) {}
    std::string str() { return text; }
};

class bool_const : public expr {    // true or false
public:
    bool value;
    bool_const(bool v) : expr(BOOL_T), value(v) {}
    std::string str() { return value ? "true" : "false"; }
};

// arithmetic: the result has the wider type of the two operands
class op : public expr {
public:
    std::string _op;
    expr *left, *right;
    op(std::string o, expr* l, expr* r);
    expr* rvalue();
};

// boolean expressions make jumping code (from Lab 10)
class boolean_expr : public node {
public:
    virtual void jump(std::string t, std::string f) = 0;
};

class relational_expr : public boolean_expr {
public:
    expr *left, *right;
    std::string relop;
    type t;                         // both sides are compared in this type
    relational_expr(expr* l, expr* r, std::string op);
    void jump(std::string t, std::string f);
};

class logical_expr : public boolean_expr {
public:
    boolean_expr *left, *right;
    std::string _op;
    logical_expr(boolean_expr* l, boolean_expr* r, std::string op) : left(l), right(r), _op(op) {}
    void jump(std::string t, std::string f);
};

class not_expr : public boolean_expr {
public:
    boolean_expr* e;
    not_expr(boolean_expr* b) : e(b) {}
    void jump(std::string t, std::string f) { e->jump(f, t); }
};

// if (a): a single expression as the condition. it must be bool, so an
// int or float is coerced: .tN=bool(a), which means a != 0
class cond_expr : public boolean_expr {
public:
    expr* e;
    cond_expr(expr* x) : e(x) {}
    void jump(std::string t, std::string f);
};

class decl : public stmt {          // declarations make no code
public:
    void gen() {}
};

class assign : public stmt {
public:
    id* left;
    expr* right;
    assign(id* l, expr* r);         // checks that right can go into left
    void gen();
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
