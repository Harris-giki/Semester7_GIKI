/* Lab 7 Example 1 (typed in from the manual)
   an ambiguous grammar for + and *. bison reports shift/reduce conflicts.
   change: the manual code has no yyerror(), so it does not compile. I added a
   small one (the same as in Lab 6).
   run: bison -d -v example.y, flex example.l, g++ example.tab.c lex.yy.c -o example1 */
%{
#include <stdio.h>
int yylex(void);
extern FILE* yyin;
void yyerror(const char *e) { printf("%s\n", e); }   /* added */
%}

%token NUM

%%
exprlist: exprlist expr '\n'
        | /* empty */
        ;

expr: expr '*' expr
    | expr '+' expr
    | NUM
    ;
%%

int main(int argc, char *argv[]) {
    if (argc == 2)
        yyin = fopen(argv[1], "r");
    yyparse();
    return 0;
}
