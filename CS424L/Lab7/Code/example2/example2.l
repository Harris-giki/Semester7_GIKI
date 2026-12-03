/* Lab 7 Example 2 lexer (typed in from the manual) */
%option noyywrap
%{
#include <stdio.h>
#include "example2.tab.h"
%}
%%
[ \t]+          ;   /* ignore whitespace */
[0-9]+          {
                    yylval = atoi(yytext);
                    return NUM;
                }
[+\n]           { return *yytext; }
.               { return *yytext; }
%%
