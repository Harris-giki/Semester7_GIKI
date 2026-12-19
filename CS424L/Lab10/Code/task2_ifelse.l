/* Lab 10 Task 2 lexer - Muhammad Haris 2023428
   same as the task 1 lexer plus the keyword else. { } are single characters. ! and ( ) are single characters,
   so the last rule returns them. "!=" is matched before "!" because flex
   takes the longest match. */
%option noyywrap
%{
#include <string>
#include <cstdlib>
#include "ast.h"
#include "task2_ifelse.tab.h"
int line = 1;
%}
%%
[ \t\r]+                ;
\n                      { line++; }
"&&"                    { return T_AND; }
"||"                    { return T_OR; }
"<="|">="|"=="|"!="|"<"|">" { yylval.relop = new std::string(yytext); return T_RELOP; }
if                      { return T_IF; }
else                    { return T_ELSE; }
[a-zA-Z_][a-zA-Z0-9_]*  { yylval.id = new std::string(yytext); return T_ID; }
[0-9]+                  { yylval.value = atoi(yytext); return NUM; }
.                       { return *yytext; }
%%
