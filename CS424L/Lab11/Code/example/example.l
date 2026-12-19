/* Lab 11 example lexer - Muhammad Haris 2023428
   keywords int and float, int constants (NUM) and float constants (FNUM).
   tok_line is the line of the last token, used in the error messages. */
%option noyywrap
%{
#include <string>
#include <cstdlib>
#include "ast.h"
#include "example.tab.h"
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
[a-zA-Z_][a-zA-Z0-9_]*  { yylval.id = new std::string(yytext); TOK(T_ID) }
[0-9]+\.[0-9]+          { yylval.text = new std::string(yytext); TOK(FNUM) }
[0-9]+                  { yylval.text = new std::string(yytext); TOK(NUM) }
.                       TOK(*yytext)
%%
