/* Lab 11 Task 1 - Muhammad Haris 2023428
   Exercise 1: Add a new type bool to the language and two constants true and false. The
   bool type can be implicitly converted into int or float. Extend the if statement so that
   it also accepts statement of the form if(a) ... with a single argument. The condition in
   the if statement must have type bool so implement coercion for the case when it is not.

   changes to the example (marked with *):
    *  D -> T_BOOL T_ID ;                     bool variables
    *  expr -> T_TRUE | T_FALSE               bool constants (bool_const)
    *  B -> expr                              if (a) with a single argument
   in ast.cpp:
     - can_coerce(): bool -> int and bool -> float are allowed, so int i = x;
       and f = x + 1.5; work. int or float -> bool is not allowed (error).
     - arithmetic on bools is done as int: x + 1 gives .t=int(x) first.
     - cond_expr: the condition of if must be bool. a bool is used as it is
       (if x goto ...). an int or float is coerced with .t=bool(a), which
       means a != 0, and then if .t goto ...
   B -> expr and B -> expr T_RELOP expr start the same way; bison decides by
   the next token (T_RELOP or not), so there is no conflict.
   run: bison -d task1_bool.y, flex task1_bool.l,
        g++ -x c++ task1_bool.tab.c lex.yy.c ast.cpp -o task1, ./task1 tests/bool.txt */
%{
#include <cstdio>
#include <iostream>
#include <string>
#include "ast.h"
using namespace std;
int yylex(void);
extern FILE* yyin;
extern int tok_line;
void yyerror(const char *);
ast::stmt* root = NULL;
int syntax_errors = 0;
%}

%union {
    std::string* id;
    std::string* text;
    std::string* relop;
    ast::expr* pe;
    ast::boolean_expr* be;
    ast::stmt* ps;
};

%token T_IF T_INT T_FLOAT
%token T_BOOL T_TRUE T_FALSE
%token T_AND T_OR
%token <relop> T_RELOP
%token <id> T_ID
%token <text> NUM FNUM
%type <pe> expr
%type <ps> S D A Seq
%type <be> B

%left T_OR
%left T_AND
%right '!'
%left '+' '-'
%left '*' '/'

%%
P: Seq          { root = $1; }
 ;

Seq: Seq S      { $$ = new ast::seq($1, $2); }
   |            { $$ = NULL; }
   ;

S: D            { $$ = $1; }
 | A            { $$ = $1; }
 | T_IF '(' B ')' S { $$ = new ast::if_stmt($3, $5); }
 ;

D: T_INT T_ID ';'   { ast::declare(*$2, ast::INT_T); $$ = new ast::decl(); }
 | T_FLOAT T_ID ';' { ast::declare(*$2, ast::FLOAT_T); $$ = new ast::decl(); }
 | T_BOOL T_ID ';'  { ast::declare(*$2, ast::BOOL_T); $$ = new ast::decl(); }
 ;

A: T_ID '=' expr ';' {
                    ast::id* t = new ast::id(*$1, ast::lookup(*$1));
                    $$ = new ast::assign(t, $3);
                }
 ;

expr: expr '+' expr     { $$ = new ast::op("+", $1, $3); }
    | expr '-' expr     { $$ = new ast::op("-", $1, $3); }
    | expr '*' expr     { $$ = new ast::op("*", $1, $3); }
    | expr '/' expr     { $$ = new ast::op("/", $1, $3); }
    | '(' expr ')'      { $$ = $2; }
    | NUM               { $$ = new ast::num(*$1); }
    | FNUM              { $$ = new ast::fnum(*$1); }
    | T_TRUE            { $$ = new ast::bool_const(true); }
    | T_FALSE           { $$ = new ast::bool_const(false); }
    | T_ID              { $$ = new ast::id(*$1, ast::lookup(*$1)); }
    ;

B: B T_AND B            { $$ = new ast::logical_expr($1, $3, "&&"); }
 | B T_OR B             { $$ = new ast::logical_expr($1, $3, "||"); }
 | '!' B                { $$ = new ast::not_expr($2); }
 | expr T_RELOP expr    { $$ = new ast::relational_expr($1, $3, *$2); }
 | expr                 { $$ = new ast::cond_expr($1); }
 ;
%%

void yyerror(const char *error)
{
    std::cout << error << " on line " << tok_line << '\n';
    syntax_errors++;
}

int main(int argc, char *argv[]) {
    if (argc == 2) {
        yyin = fopen(argv[1], "r");
        if (!yyin) { perror(argv[1]); return 1; }
    }
    if (yyparse() != 0 || syntax_errors > 0)
        return 1;
    if (ast::errors > 0) {
        cout << ast::errors << " type error(s), no code generated\n";
        return 1;
    }
    if (root) root->gen();
    ast::flush();
    return 0;
}
