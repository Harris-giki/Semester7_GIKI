/* Lab 7 Task 1 - Muhammad Haris 2023428
   Exercise: Modify the second example to evaluate expressions involving addition,
   subtraction, multiplication, division and exponentiation where the numbers might
   be integers or floating point numbers. You can use the pow function in math.h
   for exponentation.

   starting point is example 2. the grammar stays ambiguous, and the precedence
   declarations decide how each conflict is resolved:

     %left  '+' '-'          lowest, left associative:   10-4-3 = (10-4)-3
     %left  '*' '/'          higher, left associative:   100/10/5 = (100/10)/5
     %nonassoc UMINUS        unary minus (used with %prec below)
     %right '^'              highest, RIGHT associative: 2^3^2 = 2^(3^2) = 512

   grammar:
     exprlist -> exprlist expr \n | exprlist \n | exprlist error \n | e
     expr     -> expr + expr | expr - expr | expr * expr | expr / expr
               | expr ^ expr | - expr | ( expr ) | NUM

   changes from example 2:
     - the attribute type is double (%union), so 7/2 = 3.5 and 1.5 works
     - - / ^ rules added; ^ uses pow() from math.h
     - ^ is %right because a^b^c means a^(b^c) in maths
     - unary minus and brackets, so -2^2 and (2+3)^2 can be written
     - results are printed with %g, so integers print as 14 and not 14.000000
     - a wrong line prints syntax error and the parser goes on with the next line
     - division by zero prints an error instead of inf
     - yyerror() is defined (the manual's example 2 does not have one)

   run: bison -d -v task1_calc.y, flex task1_calc.l,
        g++ -x c++ task1_calc.tab.c lex.yy.c -o task1, ./task1 file.txt */
%{
#include <stdio.h>
#include <math.h>
int yylex(void);
extern FILE* yyin;
extern int tok_line;
void yyerror(const char *e) { printf("%s on line %d\n", e, tok_line); }

int div_zero = 0;           /* set when a / by 0 happens in the current line */
%}

%union {
    double value;
}

%token <value> NUM
%type <value> expr

%left '+' '-'
%left '*' '/'
%nonassoc UMINUS
%right '^'

%%
exprlist: exprlist expr '\n'    {
                                    if (div_zero) printf("error on line %d: division by zero\n", tok_line);
                                    else printf("result: %g\n", $2);
                                    div_zero = 0;
                                }
        | exprlist '\n'         /* empty line */
        | exprlist error '\n'   { yyerrok; div_zero = 0; }
        | /* empty */
        ;

expr: expr '+' expr             { $$ = $1 + $3; }
    | expr '-' expr             { $$ = $1 - $3; }
    | expr '*' expr             { $$ = $1 * $3; }
    | expr '/' expr             {
                                    if ($3 == 0) { div_zero = 1; $$ = 0; }
                                    else $$ = $1 / $3;
                                }
    | expr '^' expr             { $$ = pow($1, $3); }
    | '-' expr %prec UMINUS     { $$ = -$2; }
    | '(' expr ')'              { $$ = $2; }
    | NUM                       { $$ = $1; }
    ;
%%

int main(int argc, char *argv[]) {
    if (argc == 2) {
        yyin = fopen(argv[1], "r");
        if (!yyin) { perror(argv[1]); return 1; }
    }
    yyparse();
    return 0;
}
