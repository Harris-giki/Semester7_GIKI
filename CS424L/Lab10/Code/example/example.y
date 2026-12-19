/* Lab 10 example (typed in from the manual) - Muhammad Haris 2023428
   bison parser for assignments and if statements whose condition is a
   boolean expression with && and relational operators. the tree is walked
   to make jumping code.
   changes to make it build:
     - <sstream> is included for Temp()
     - P: Seq checks for NULL and calls ast::flush() to print the last label
   run: bison -d example.y, flex example.l,
        g++ -x c++ example.tab.c lex.yy.c ast.cpp -o example, ./example input.txt */
%{
#include <cstdio>
#include <iostream>
#include <sstream>
#include <string>
#include "ast.h"
using namespace std;
int yylex(void);
extern FILE* yyin;
void yyerror(const char *);
string Temp();
int var = 0;
%}

%union {
    int value;
    std::string* id;
    std::string* relop;
    ast::expr* pe;
    ast::boolean_expr* be;
    ast::stmt* ps;
};

%token T_IF
%token T_AND
%token T_OR
%token <relop> T_RELOP
%token <id> T_ID
%token <value> NUM
%type <pe> expr
%type <ps> A
%type <ps> S
%type <be> B
%type <ps> Seq

%left '+' '-'
%left '*' '/'
%left T_AND
%left T_OR

%%
P: Seq          {
                    // walk syntax tree to generate code
                    if ($1) $1->gen();
                    ast::flush();
                }
 ;

Seq: Seq S      { $$ = new ast::seq($1, $2); }
   |            { $$ = NULL; }
   ;

S: A            { $$ = $1; }
 | T_IF '(' B ')' S {
                    $$ = new ast::if_stmt($3, $5);
                }
 ;

A: T_ID '=' expr ';' {
                    ast::id *t = new ast::id(*$1);
                    ast::expr* p = new ast::assign(t, $3);
                    $$ = new ast::eval(p);
                }
 ;

expr: expr '+' expr {
                    $$ = new ast::op("+", $1, $3);
                }
    | expr '*' expr {
                    $$ = new ast::op("*", $1, $3);
                }
    | NUM       {
                    $$ = new ast::num($1);
                }
    | T_ID      {
                    $$ = new ast::id(*$1);
                }
    ;

B: B T_AND B    { $$ = new ast::logical_expr($1, $3, "&&"); }
 | expr T_RELOP expr { $$ = new ast::relational_expr($1, $3, *$2); }
 ;
%%

// Creates a new temporary variable such as ".L5"
string Temp() {
    stringstream t;
    t << ".L" << var;
    var++;
    return t.str();
}

void yyerror(const char *error)
{
    std::cout << error << '\n';
}

int main(int argc, char *argv[]) {
    if (argc == 2)
        yyin = fopen(argv[1], "r");
    yyparse();
    return 0;
}
