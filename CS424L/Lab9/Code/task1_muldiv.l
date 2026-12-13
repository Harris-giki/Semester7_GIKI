/* Lab 9 Task 1 - Muhammad Haris 2023428
   Exercise 1: The example above only has the addition and subraction operators. Add support
   for multiplication and division (with the correct precedence) to the above example.

   * and / must bind tighter than + and -, so the grammar gets one more level,
   the same way as in the expr/term/factor grammar:
       rel   -> add
       add   -> term add'          add'  -> addop term add'  | epsilon
       term  -> factor term'       term' -> mulop factor term' | epsilon
       factor-> id | num
   addop is T_OP (+ -), mulop is the new token T_MULOP (* /).
   because add calls term, a*b is made into one node before + sees it, so
   a+b*c is a+(b*c).

   associativity: the handout's addp() puts each new operator on the RIGHT of
   the one before, so 10-4-3 is done as 10-(4-3) = 9 (it should be (10-4)-3 = 3).
   here add' and term' are written as loops: the tree built so far is the left
   child of the next operator (like passing it down as an inherited attribute),
   so all four operators group to the left. the rest of the parser is the same
   as the handout.

   run: flex -o lex.yy.cpp task1_muldiv.l, g++ lex.yy.cpp -o task1, ./task1 tests/task1.txt */
%option noyywrap
%{
#include <iostream>
#include <cstdlib>
#include "ast.h"
using namespace std;

// define token labels
const int T_IF = 310;
const int T_OTHER = 320;
const int T_ID = 350;
const int T_NUM = 360;
const int T_RELOP = 370;
const int T_OP = 380;       // + -
const int T_MULOP = 390;    // * /   (new)

int lookahead;
int line = 1;

void match(int);
void error();
ast::stmt* stmts();
ast::stmt* stmt();
ast::stmt* program();
ast::stmt* block();
ast::expr* expr();
ast::expr* rp();
ast::expr* rel();
ast::expr* add();
ast::expr* term();      // new
ast::expr* factor();
%}

alpha       [a-zA-Z_]
alphanum    [0-9a-zA-Z_]
digit       [0-9]

%%
[ \t\r]+                ;
\n                      { line++; }
\<|\<=|\>=|==|\>        { return T_RELOP; }
\+|\-                   { return T_OP; }
\*|\/                   { return T_MULOP; }
if                      { return T_IF; }
{alpha}{alphanum}*      { return T_ID; }
{digit}+                { return T_NUM; }
.                       { return *yytext; }
%%

int main(int argc, char* argv[])
{
    if (argc == 2) {
        yyin = fopen(argv[1], "r");
        if (!yyin) { perror(argv[1]); return 1; }
    }
    lookahead = yylex();
    ast::stmt* s = program();
    // check trailing input
    if (lookahead)
        error();
    // generate code. s points to the root
    if (s)
        s->gen();
    return 0;
}

ast::stmt* program() {
    return block();
}

ast::stmt* block() {
    ast::stmt* s = NULL;
    if (lookahead == '{') {
        match('{'); s = stmts(); match('}');
    } else
        error();
    return s;
}

ast::stmt* stmts() {
    switch (lookahead) {
        case T_ID:
        case T_IF: {
            ast::stmt* l = stmt();
            ast::stmt* r = stmts();
            return new ast::seq(l, r);
        }
        case '{':
            return block();
        default:
            return NULL;
    }
}

ast::stmt* stmt() {
    ast::expr* e;
    ast::stmt* s;
    switch (lookahead) {
        case T_ID:
            e = expr(); match(';');
            return new ast::eval(e);
        case T_IF:
            match(T_IF); match('('); e = expr(); match(')'); s = stmt();
            return new ast::if_stmt(e, s);
        case '{':
            return block();
        default:
            error();
    }
    return NULL;
}

// expr -> rel rp
ast::expr* expr() {
    ast::expr *left, *right;
    switch (lookahead) {
        case T_ID:
        case T_NUM:
            left = rel(); right = rp();
            if (right == NULL)
                return left;
            return new ast::assign(left, right);
        default:
            error();
    }
    return NULL;
}

// rp -> = expr | epsilon       FOLLOW(rp) is ), ;
ast::expr* rp() {
    switch (lookahead) {
        case '=':
            match('=');
            return expr();
        case ')':
        case ';':
            return NULL;
        default:
            error();
    }
    return NULL;
}

ast::expr* rel() {
    return add();
}

// add -> term add'
// add' -> addop term add' | epsilon      (written as a loop)
ast::expr* add() {
    ast::expr* left = term();
    while (lookahead == T_OP) {
        string sop(yytext);             // "+" or "-"
        match(T_OP);
        ast::expr* right = term();
        left = new ast::op(left, right, sop);
    }
    return left;
}

// term -> factor term'
// term' -> mulop factor term' | epsilon   (written as a loop)
ast::expr* term() {
    ast::expr* left = factor();
    while (lookahead == T_MULOP) {
        string sop(yytext);             // "*" or "/"
        match(T_MULOP);
        ast::expr* right = factor();
        left = new ast::op(left, right, sop);
    }
    return left;
}

ast::expr* factor() {
    string name(yytext);
    int value;
    switch (lookahead) {
        case T_ID:
            match(T_ID);
            return new ast::id(name);
        case T_NUM:
            value = atoi(yytext);
            match(T_NUM);
            return new ast::num(value);
        default:
            error();
    }
    return NULL;
}

void match(int terminal)
{
    if (lookahead == terminal)
        lookahead = yylex();
    else
        error();
}

void error() {
    cerr << "syntax error on line " << line << "\n";
    exit(1);
}
