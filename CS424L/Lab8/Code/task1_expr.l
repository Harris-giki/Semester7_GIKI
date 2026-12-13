/* Lab 8 Task 1 lexer - Muhammad Haris 2023428
   same as example.l; the new characters - / ( ) are single characters, so the
   last rule already returns them. it also counts lines for error messages. */
%option noyywrap
%{
#include <string>
#include <cstdlib>
#include "ast.h"
#include "task1_expr.tab.h"
int line = 1;
%}
%%
[ \t\r]+                ;
\n                      { line++; }
if                      { return T_IF; }
[a-zA-Z_][a-zA-Z0-9_]*  { yylval.id = new std::string(yytext); return T_ID; }
[0-9]+                  { yylval.value = atoi(yytext); return NUM; }
.                       { return *yytext; }
%%
