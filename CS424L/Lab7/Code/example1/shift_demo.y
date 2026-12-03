/* Lab 7 - my addition to example 1 (not in the manual)
   example 2's actions on example 1's grammar, with NO %left lines.
   bison still reports the 4 shift/reduce conflicts and resolves them by
   shifting, so this shows what that default actually computes.
   run: bison -d shift_demo.y, flex shift_demo.l, g++ shift_demo.tab.c lex.yy.c -o shift_demo */
%{
#include <stdio.h>
int yylex(void);
extern FILE* yyin;
void yyerror(const char *e) { printf("%s\n", e); }   /* added */
%}

%token NUM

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
