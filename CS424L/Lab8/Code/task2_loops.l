/* Lab 8 Task 2 lexer - Muhammad Haris 2023428
   same as the task 1 lexer, plus the keywords while and do. { } are single
   characters, so the last rule returns them. */
%option noyywrap
%{
#include <string>
#include <cstdlib>
#include "ast.h"
#include "task2_loops.tab.h"
int line = 1;
%}
%%
[ \t\r]+                ;
\n                      { line++; }
if                      { return T_IF; }
while                   { return T_WHILE; }
do                      { return T_DO; }
[a-zA-Z_][a-zA-Z0-9_]*  { yylval.id = new std::string(yytext); return T_ID; }
[0-9]+                  { yylval.value = atoi(yytext); return NUM; }
.                       { return *yytext; }
%%
