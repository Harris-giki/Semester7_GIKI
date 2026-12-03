/* Lab 6 Example 2 (typed in from the manual)
   same grammar as example 1, with semantic actions that compute the value.
   run: bison -d example2.y, flex example2.l, g++ example2.tab.c lex.yy.c -o example2 */
%{
#include <cstdio>
#include <cstdlib>
#include <iostream>
using namespace std;

// declare lexical analyzer. This will be generated using lex.
int yylex(void);
// input file pointer
extern FILE* yyin;
// This function is called on error
void yyerror(const char *);
%}

/* tokens will be declared in the .y file now */
%token NUM

%%
exprlist: exprlist expr ';'     { printf(" %d\n", $2); }
        | /* empty */
        ;

expr: term                      { $$ = $1; }
    | expr '+' term             { $$ = $1 + $3; }
    ;

term: NUM                       { $$ = $1; }
    ;
%%

void yyerror(const char *error)
{
    std::cerr << error << '\n';
}

int main(int argc, char *argv[]) {
    if (argc == 2)
        yyin = fopen(argv[1], "r");
    // run parser
    yyparse();
    return 0;
}
