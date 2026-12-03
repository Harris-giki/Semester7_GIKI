/* Lab 7 lexer for shift_demo.y (same as example 2) */
%option noyywrap
%{
#include <stdio.h>
#include "shift_demo.tab.h"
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
