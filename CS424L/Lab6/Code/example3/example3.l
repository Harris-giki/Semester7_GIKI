/* Lab 6 Example 3 lexer (typed in from the manual) */
%option noyywrap
%{
#include "example3.tab.h"
%}
%%
[ \t]+                  ;   /* ignore whitespace */
[0-9]+(\.[0-9]+)?       {
                            /* yylval is a union */
                            yylval.value = atof(yytext);
                            return NUM;
                        }
.                       { return *yytext; }
%%
