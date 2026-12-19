/* Lab 10 Task 1 - Muhammad Haris 2023428
   Exercise 1: Complete given example for the complete set of logical operators. For this
   you will need to add code to the ast.cpp file and the parser file.

   the logical operators are && || and !. changes to the example:
     B -> B T_AND B          (was there)
        * | B T_OR B         { new logical_expr($1, $3, "||") }
        * | '!' B            { new not_expr($2) }
        * | '(' B ')'        { $$ = $2 }  brackets to group conditions
          | expr T_RELOP expr
   precedence: the manual had %left T_AND before %left T_OR, which gives ||
   a HIGHER precedence than &&. in C && binds tighter, so I swapped them:
   || is lowest, then &&, then ! (highest). - and / were added to expr too.
   ast.cpp: logical_expr::jump() does || and not_expr::jump() swaps t and f,
   so ! makes no code at all.

   run: bison -d task1_logic.y, flex task1_logic.l,
        g++ -x c++ task1_logic.tab.c lex.yy.c ast.cpp -o task1, ./task1 tests/logic.txt */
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
 | T_IF '(' B ')' S { $$ = new ast::if_stmt($3, $5); }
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
