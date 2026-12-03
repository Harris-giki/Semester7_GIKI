/* Lab 6 Task 1 - Muhammad Haris 2023428
   Exercise: Change the last example above to include subtraction, division,
   multiplication and parentheses in expressions. Handle floating point numbers.

   starting point is example 3 (the attributes are doubles).
   grammar (new rules marked with *):
     exprlist -> exprlist expr ;
               | e
     expr     -> expr + term
             * | expr - term
               | term
   *  term     -> term * factor
   *           | term / factor
   *           | factor
   *  factor   -> NUM
   *           | ( expr )
   *           | - factor            (unary minus, so -2.5 also works)

   * and / are one level below + and - (term instead of expr), so they bind
   tighter. all the rules are left recursive, so 10-4-3 is (10-4)-3 = 3.
   the grammar is not ambiguous, so bison gives no conflicts.

   other changes:
     - a wrong expression does not stop the program. the rule
       exprlist -> exprlist error ; skips to the next ; and goes on
     - division by zero prints an error instead of inf
     - the lexer counts lines so errors say the line number

   run: bison -d task1_calc.y, flex task1_calc.l,
        g++ task1_calc.tab.c lex.yy.c -o task1, ./task1 file.txt */
%{
#include <cstdio>
#include <iostream>
int yylex(void);
extern FILE* yyin;
extern int line;
void yyerror(const char *);

bool div_zero = false;      // set when a / by 0 happens in the current expression
%}

%union {
    double value;
}

%token <value> NUM
%type <value> expr term factor

%%
exprlist: exprlist expr ';'     {
                                    if (div_zero)
                                        std::cout << "error on line " << line << ": division by zero\n";
                                    else
                                        printf("%f\n", $2);
                                    div_zero = false;
                                }
        | exprlist error ';'    { yyerrok; div_zero = false; }
        | /* empty */
        ;

expr: expr '+' term             { $$ = $1 + $3; }
    | expr '-' term             { $$ = $1 - $3; }
    | term                      { $$ = $1; }
    ;

term: term '*' factor           { $$ = $1 * $3; }
    | term '/' factor           {
                                    if ($3 == 0) { div_zero = true; $$ = 0; }
                                    else $$ = $1 / $3;
                                }
    | factor                    { $$ = $1; }
    ;

factor: NUM                     { $$ = $1; }
      | '(' expr ')'            { $$ = $2; }
      | '-' factor              { $$ = -$2; }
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
