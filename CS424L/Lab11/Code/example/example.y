/* Lab 11 example - Muhammad Haris 2023428
   the manual only shows the input and the output for this example, so I
   wrote the parser. it is the Lab 10 parser with declarations and types:
     D -> T_INT T_ID ;  |  T_FLOAT T_ID ;     put the name in the symbol table
     expr -> NUM (int) | FNUM (float) | T_ID (type from the symbol table) | ...
   ast.cpp checks the types when a node is made and converts int to float
   when needed (type coercion). float can not go into an int variable.
   code is only generated if there were no syntax or type errors.
   run: bison -d example.y, flex example.l,
        g++ -x c++ example.tab.c lex.yy.c ast.cpp -o example, ./example input.txt */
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
    | T_ID              { $$ = new ast::id(*$1, ast::lookup(*$1)); }
    ;

B: B T_AND B            { $$ = new ast::logical_expr($1, $3, "&&"); }
 | B T_OR B             { $$ = new ast::logical_expr($1, $3, "||"); }
 | '!' B                { $$ = new ast::not_expr($2); }
 | expr T_RELOP expr    { $$ = new ast::relational_expr($1, $3, *$2); }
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
