/* Lab 7 Task 1 lexer - Muhammad Haris 2023428
   based on the example lexer, with these changes:
     - numbers can be integers or floating point (12, 3.75, .5, 2.)
       and the value goes into yylval.value (a double) with atof
     - '\n' is still returned to the parser because it ends an expression,
       and the lexer also counts lines. tok_line keeps the line of the last
       token, because an error found at a '\n' belongs to the line it ends
     - '\r' is ignored so files saved on Windows also work */
%option noyywrap
%{
#include <stdio.h>
#include <stdlib.h>
#include "task1_calc.tab.h"
int line = 1;       /* current line of the input */
int tok_line = 1;   /* line of the last token, used in error messages */
%}

digit   [0-9]

%%
[ \t\r]+                                ;   /* ignore whitespace */
{digit}+(\.{digit}*)?|\.{digit}+        {
                                            yylval.value = atof(yytext);
                                            tok_line = line;
                                            return NUM;
                                        }
\n                                      { tok_line = line++; return '\n'; }
.                                       { tok_line = line; return *yytext; }
%%
