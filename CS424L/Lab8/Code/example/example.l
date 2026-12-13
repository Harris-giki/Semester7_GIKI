/* Lab 8 example lexer - Muhammad Haris 2023428
   the manual does not print the flex file for this example, so I wrote it.
   T_ID gives its name in yylval.id, NUM gives its value in yylval.value. */
%option noyywrap
%{
#include <string>
#include <cstdlib>
#include "ast.h"
#include "example.tab.h"
%}
%%
[ \t\r\n]+              ;
if                      { return T_IF; }
[a-zA-Z_][a-zA-Z0-9_]*  { yylval.id = new std::string(yytext); return T_ID; }
[0-9]+                  { yylval.value = atoi(yytext); return NUM; }
.                       { return *yytext; }
%%
