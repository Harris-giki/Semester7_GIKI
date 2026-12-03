/* Lab 7 Example 1 lexer (typed in from the manual) */
%option noyywrap
%{
#include <stdio.h>
#include "example.tab.h"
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
