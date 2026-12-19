/* Lab 11 Task 1 lexer - Muhammad Haris 2023428
   same as example.l plus the keywords bool, true and false. */
%option noyywrap
%{
#include <string>
#include <cstdlib>
#include "ast.h"
#include "task1_bool.tab.h"
int line = 1;
int tok_line = 1;
#define TOK(x) { tok_line = line; return x; }
%}
%%
[ \t\r]+                ;
\n                      { line++; }
"&&"                    TOK(T_AND)
"||"                    TOK(T_OR)
"<="|">="|"=="|"!="|"<"|">" { yylval.relop = new std::string(yytext); TOK(T_RELOP) }
if                      TOK(T_IF)
int                     TOK(T_INT)
float                   TOK(T_FLOAT)
bool                    TOK(T_BOOL)
true                    TOK(T_TRUE)
false                   TOK(T_FALSE)
[a-zA-Z_][a-zA-Z0-9_]*  { yylval.id = new std::string(yytext); TOK(T_ID) }
[0-9]+\.[0-9]+          { yylval.text = new std::string(yytext); TOK(FNUM) }
[0-9]+                  { yylval.text = new std::string(yytext); TOK(NUM) }
.                       TOK(*yytext)
%%
