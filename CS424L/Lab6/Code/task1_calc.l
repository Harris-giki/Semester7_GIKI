/* Lab 6 Task 1 lexer - Muhammad Haris 2023428
   same as example 3, plus:
     - newlines are skipped and counted (in the example they were echoed,
       because no rule matched \n and flex prints unmatched input)
     - numbers like .5 and 5. are also accepted
   the operators + - * / ( ) ; are single characters, so the last rule
   returns them as their own character code, like in the examples. */
%option noyywrap
%{
#include <cstdlib>
#include "task1_calc.tab.h"
int line = 1;
%}

digit   [0-9]

%%
[ \t\r]+                                ;   /* ignore whitespace */
\n                                      { line++; }
{digit}+(\.{digit}*)?|\.{digit}+        {
                                            yylval.value = atof(yytext);
                                            return NUM;
                                        }
.                                       { return *yytext; }
%%
