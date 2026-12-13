/* Lab 8 Task 1 - Muhammad Haris 2023428
   Exercise 1: The example above has expressions with addition and multiplication. Add
   support for division and subtraction and subexpressions. You should be able to
   translate expressions of the form a*(b+2)+5/d.

   changes to the example grammar (new rules marked with *):
     expr -> expr + expr
           * | expr - expr       { $$ = new op("-", $1, $3) }
             | expr * expr
           * | expr / expr       { $$ = new op("/", $1, $3) }
           * | ( expr )          { $$ = $2 }   no new node, the brackets only
                                               change the shape of the tree
             | NUM | T_ID
   the %left lines were already in the example and give * / higher precedence
   than + -, all left associative. op keeps the operator as a string, so ast.h
   needs no change for this exercise.

   run: bison -d task1_expr.y, flex task1_expr.l,
        g++ -x c++ task1_expr.tab.c lex.yy.c ast.cpp -o task1, ./task1 tests/task1.txt */
%{
#include <cstdio>
#include <iostream>
#include <string>
#include "ast.h"
using namespace std;
int yylex(void);
extern FILE* yyin;
extern int line;
void yyerror(const char *);
%}

%union {
    int value;
    std::string* id;
    ast::expr* pe;
    ast::stmt* ps;
};

%token T_IF
%token <id> T_ID
%token <value> NUM
%type <pe> expr
%type <ps> A
%type <ps> S
%type <ps> Seq

%left '+' '-'
%left '*' '/'

%%
P: Seq          { if ($1) $1->gen(); }
 ;

Seq: Seq S      { $$ = new ast::seq($1, $2); }
   | /* empty */ { $$ = NULL; }
   ;

S: A            { $$ = $1; }
 | T_IF '(' expr ')' S { $$ = new ast::if_stmt($3, $5); }
 ;

A: T_ID '=' expr ';' {
                    ast::id *t = new ast::id(*$1);
                    ast::expr* p = new ast::assign(t, $3);
                    $$ = new ast::eval(p);
                }
 ;

expr: expr '+' expr     { $$ = new ast::op("+", $1, $3); }
    | expr '-' expr     { $$ = new ast::op("-", $1, $3); }
    | expr '*' expr     { $$ = new ast::op("*", $1, $3); }
    | expr '/' expr     { $$ = new ast::op("/", $1, $3); }
    | '(' expr ')'      { $$ = $2; }
    | NUM               { $$ = new ast::num($1); }
    | T_ID              { $$ = new ast::id(*$1); }
    ;
%%

void yyerror(const char *error)
{
    std::cout << error << " on line " << line << '\n';
}

int main(int argc, char *argv[]) {
    if (argc == 2) {
        yyin = fopen(argv[1], "r");
        if (!yyin) { perror(argv[1]); return 1; }
    }
    yyparse();
    return 0;
}
