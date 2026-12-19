/* Lab 10 Task 1 lexer - Muhammad Haris 2023428
   same as example.l plus a line counter. ! and ( ) are single characters,
   so the last rule returns them. "!=" is matched before "!" because flex
   takes the longest match. */
%option noyywrap
%{
#include <string>
#include <cstdlib>
#include "ast.h"
#include "task1_logic.tab.h"
int line = 1;
%}
%%
[ \t\r]+                ;
\n                      { line++; }
"&&"                    { return T_AND; }
"||"                    { return T_OR; }
"<="|">="|"=="|"!="|"<"|">" { yylval.relop = new std::string(yytext); return T_RELOP; }
if                      { return T_IF; }
[a-zA-Z_][a-zA-Z0-9_]*  { yylval.id = new std::string(yytext); return T_ID; }
[0-9]+                  { yylval.value = atoi(yytext); return NUM; }
.                       { return *yytext; }
%%
