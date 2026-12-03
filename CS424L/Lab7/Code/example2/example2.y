/* Lab 7 Example 2 (typed in from the manual)
   the same grammar, made unambiguous with %left precedence declarations.
   it also computes the value of the expression.
   change: yyerror() added, like in example 1.
   run: bison -d -v example2.y, flex example2.l, g++ example2.tab.c lex.yy.c -o example2 */
%{
#include <stdio.h>
int yylex(void);
extern FILE* yyin;
void yyerror(const char *e) { printf("%s\n", e); }   /* added */
%}

%token NUM
%left '+' '-'
%left '*' '/'

%%
exprlist: exprlist expr '\n'    { printf("result: %d\n", $2); }
        | /* empty */
        ;

expr: expr '+' expr             { $$ = $1 + $3; }
    | expr '*' expr             { $$ = $1 * $3; }
    | NUM                       { $$ = $1; }
    ;
%%

int main(int argc, char *argv[]) {
    if (argc == 2)
        yyin = fopen(argv[1], "r");
    yyparse();
    return 0;
}
