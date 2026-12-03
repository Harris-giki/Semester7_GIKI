/* Lab 6 Example 2 lexer (typed in from the manual) */
%option noyywrap
%{
#include "example2.tab.h"
%}
%%
[ \t]+          ;   /* ignore whitespace */
[0-9]+          {
                    yylval = atoi(yytext);
                    return NUM;
                }
.               { return *yytext; }
%%
