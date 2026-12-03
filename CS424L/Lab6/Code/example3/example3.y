/* Lab 6 Example 3 (typed in from the manual)
   the attributes are now doubles, so floating point numbers can be added.
   run: bison -d example3.y, flex example3.l, g++ example3.tab.c lex.yy.c -o example3 */
%{
#include <cstdio>
#include <iostream>
int yylex(void);
extern FILE* yyin;
void yyerror(const char *);
%}

/* type of yylval is now union with a single float inside */
/* %union redefines the type of the attributes */
%union {
    double value;
}

%token <value> NUM
/* this redefines the attribute type for the non-terminals */
%type <value> term expr

%%
exprlist: exprlist expr ';'     { printf("%f\n", $2); }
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
    yyparse();
    return 0;
}
