/* Lab 10 Task 2 - Muhammad Haris 2023428
   Exercise 2: Add support for translating if/else statements. Make sure to check that the
   jumps work when the statement is deeply nested.

   built on task 1 (all logical operators). new rules (marked with *):
     S -> A
        | T_IF ( B ) S                    %prec LOWER_THAN_ELSE
      * | T_IF ( B ) S T_ELSE S           { new if_else_stmt($3, $5, $7) }
      * | { Seq }                         a block, to nest more statements
   dangling else: in "if (B) if (B) S else S" bison can shift the else or
   reduce the inner if. %nonassoc LOWER_THAN_ELSE / %nonassoc T_ELSE makes it
   shift, so the else goes with the nearest if, like in C (no conflicts).
   if_else_stmt::gen() in ast.cpp makes the labels t, f and next. labels are
   made when gen() runs, so every nested if gets its own labels.

   run: bison -d task2_ifelse.y, flex task2_ifelse.l,
        g++ -x c++ task2_ifelse.tab.c lex.yy.c ast.cpp -o task2, ./task2 tests/ifelse.txt */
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
    std::string* relop;
    ast::expr* pe;
    ast::boolean_expr* be;
    ast::stmt* ps;
};

%token T_IF T_ELSE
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

%nonassoc LOWER_THAN_ELSE
%nonassoc T_ELSE
%left T_OR
%left T_AND
%right '!'
%left '+' '-'
%left '*' '/'

%%
P: Seq          { if ($1) $1->gen(); ast::flush(); }
 ;

Seq: Seq S      { $$ = new ast::seq($1, $2); }
   |            { $$ = NULL; }
   ;

S: A            { $$ = $1; }
 | T_IF '(' B ')' S %prec LOWER_THAN_ELSE { $$ = new ast::if_stmt($3, $5); }
 | T_IF '(' B ')' S T_ELSE S  { $$ = new ast::if_else_stmt($3, $5, $7); }
 | '{' Seq '}'  { $$ = $2 ? $2 : new ast::seq(NULL, NULL); }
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
    | NUM               { $$ = new ast::num($1); }
    | T_ID              { $$ = new ast::id(*$1); }
    ;

B: B T_AND B            { $$ = new ast::logical_expr($1, $3, "&&"); }
 | B T_OR B             { $$ = new ast::logical_expr($1, $3, "||"); }
 | '!' B                { $$ = new ast::not_expr($2); }
 | '(' B ')'            { $$ = $2; }
 | expr T_RELOP expr    { $$ = new ast::relational_expr($1, $3, *$2); }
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
