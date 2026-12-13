/* Lab 8 Task 2 - Muhammad Haris 2023428
   Exercise 2: Add support for while and do-while loops to the example.

   built on task 1, so the expressions have + - * / and brackets.
   new rules (marked with *):
     S -> A
        | T_IF ( expr ) S
      * | T_WHILE ( expr ) S          { $$ = new while_stmt($3, $5) }
      * | T_DO S T_WHILE ( expr ) ;   { $$ = new do_stmt($2, $5) }
      * | { Seq }                     { $$ = $2, or an empty seq for {} }
   a loop body is one statement, so the block rule is needed to put more
   than one statement in a loop (the example grammar had no blocks).
   while_stmt and do_stmt are in ast.h / ast.cpp and make the same code as
   in Lab 5, except the condition can now be an expression that needs
   temporaries. for while, that code goes after the begin label so the
   condition is computed again on every round.

   run: bison -d task2_loops.y, flex task2_loops.l,
        g++ -x c++ task2_loops.tab.c lex.yy.c ast.cpp -o task2, ./task2 tests/loops.txt */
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

%token T_IF T_WHILE T_DO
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
 | T_IF '(' expr ')' S          { $$ = new ast::if_stmt($3, $5); }
 | T_WHILE '(' expr ')' S       { $$ = new ast::while_stmt($3, $5); }
 | T_DO S T_WHILE '(' expr ')' ';' { $$ = new ast::do_stmt($2, $5); }
 | '{' Seq '}'                  { $$ = $2 ? $2 : new ast::seq(NULL, NULL); }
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
