/* Lab 10 example lexer - Muhammad Haris 2023428
   the manual does not print the flex file, so I wrote it.
   relational operators come as T_RELOP with the operator text in yylval. */
%option noyywrap
%{
#include <string>
#include <cstdlib>
#include "ast.h"
#include "example.tab.h"
%}
%%
[ \t\r\n]+              ;
"&&"                    { return T_AND; }
"||"                    { return T_OR; }
"<="|">="|"=="|"!="|"<"|">" { yylval.relop = new std::string(yytext); return T_RELOP; }
if                      { return T_IF; }
[a-zA-Z_][a-zA-Z0-9_]*  { yylval.id = new std::string(yytext); return T_ID; }
[0-9]+                  { yylval.value = atoi(yytext); return NUM; }
.                       { return *yytext; }
%%
