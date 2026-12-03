"""
PHASE 1: LEXICAL ANALYZER  (built with PLY's "lex" tool)

The lexer reads the source code as one long string of characters and
groups the characters into TOKENS (keywords, identifiers, numbers,
operators, ...). It also throws away spaces and comments.

How PLY lex works:
  * `tokens` is the list of all token names.
  * A variable  t_NAME = r'regex'      defines a simple token.
  * A function  def t_NAME(t): r'regex'  defines a token that needs extra work
    (e.g. converting "42" into the integer 42).
  * PLY tries function rules first (in the order they are written), then
    string rules (longest regex first, so "==" is matched before "=").
"""

import ply.lex as lex
from .errors import CompileError

# ---------------------------------------------------------------------------
# Keywords (reserved words). An identifier that matches one of these
# becomes a keyword token instead of an ID token.
# ---------------------------------------------------------------------------
reserved = {
    'int': 'INT',
    'float': 'FLOAT',
    'bool': 'BOOL',
    'void': 'VOID',
    'if': 'IF',
    'else': 'ELSE',
    'while': 'WHILE',
    'for': 'FOR',
    'return': 'RETURN',
    'break': 'BREAK',
    'continue': 'CONTINUE',
    'struct': 'STRUCT',
    'class': 'CLASS',
    'this': 'THIS',
    'true': 'TRUE',
    'false': 'FALSE',
    'print': 'PRINT',
}

# All token names (PLY requires this list)
tokens = [
    'ID', 'INT_LIT', 'FLOAT_LIT', 'STRING_LIT',
    # arithmetic operators
    'PLUS', 'MINUS', 'TIMES', 'DIVIDE', 'MOD',
    # relational and logical operators
    'EQ', 'NE', 'LT', 'LE', 'GT', 'GE', 'AND', 'OR', 'NOT',
    # assignment
    'ASSIGN',
    # punctuation
    'LPAREN', 'RPAREN', 'LBRACE', 'RBRACE', 'LBRACKET', 'RBRACKET',
    'SEMI', 'COMMA', 'DOT',
] + list(reserved.values())

# ---------------------------------------------------------------------------
# Simple tokens (regular expressions only)
# ---------------------------------------------------------------------------
t_PLUS = r'\+'
t_MINUS = r'-'
t_TIMES = r'\*'
t_DIVIDE = r'/'
t_MOD = r'%'
t_EQ = r'=='
t_NE = r'!='
t_LE = r'<='
t_GE = r'>='
t_LT = r'<'
t_GT = r'>'
t_AND = r'&&'
t_OR = r'\|\|'
t_NOT = r'!'
t_ASSIGN = r'='
t_LPAREN = r'\('
t_RPAREN = r'\)'
t_LBRACE = r'\{'
t_RBRACE = r'\}'
t_LBRACKET = r'\['
t_RBRACKET = r'\]'
t_SEMI = r';'
t_COMMA = r','
t_DOT = r'\.'

# Characters to skip (spaces, tabs). Newlines are handled by t_newline.
t_ignore = ' \t\r'


# ---------------------------------------------------------------------------
# Tokens that need some code (function rules are tried in this order)
# ---------------------------------------------------------------------------
def t_COMMENT_BLOCK(t):
    r'/\*(.|\n)*?\*/'
    t.lexer.lineno += t.value.count('\n')   # keep line numbers correct
    # no return -> comment is discarded


def t_COMMENT_UNCLOSED(t):
    r'/\*(.|\n)*'
    raise CompileError('Lexical', "unterminated comment '/*'", t.lineno)


def t_COMMENT_LINE(t):
    r'//[^\n]*'
    # no return -> comment is discarded


def t_BAD_IDENTIFIER(t):
    r'\d+[A-Za-z_][A-Za-z0-9_]*'
    raise CompileError('Lexical', "invalid identifier '%s' (identifiers cannot start with a digit)"
                       % t.value, t.lineno)


def t_FLOAT_LIT(t):
    r'\d+\.\d+'
    t.value = float(t.value)
    return t


def t_INT_LIT(t):
    r'\d+'
    t.value = int(t.value)
    return t


def t_STRING_LIT(t):
    r'"([^"\\\n]|\\.)*"'
    text = t.value[1:-1]                 # remove the quotes
    text = (text.replace('\\n', '\n').replace('\\t', '\t')
                .replace('\\"', '"').replace('\\\\', '\\'))
    t.value = text
    return t


def t_ID(t):
    r'[A-Za-z_][A-Za-z0-9_]*'
    t.type = reserved.get(t.value, 'ID')   # keyword or identifier?
    return t


def t_newline(t):
    r'\n+'
    t.lexer.lineno += len(t.value)


def t_error(t):
    if t.value[0] == '"':
        raise CompileError('Lexical', 'unterminated string literal', t.lineno)
    raise CompileError('Lexical', "illegal character '%s'" % t.value[0], t.lineno)


# ---------------------------------------------------------------------------
# Helper functions used by the rest of the compiler
# ---------------------------------------------------------------------------
def build_lexer():
    """Create a fresh lexer object (line numbers start at 1)."""
    return lex.lex()


def find_column(source, lexpos):
    """Column number (starting at 1) of a character position."""
    line_start = source.rfind('\n', 0, lexpos) + 1
    return lexpos - line_start + 1


def tokenize(source):
    """Run only the lexer and return a list of (type, value, line, column)."""
    lexer = build_lexer()
    lexer.input(source)
    result = []
    for tok in lexer:
        result.append((tok.type, tok.value, tok.lineno, find_column(source, tok.lexpos)))
    return result


def tokens_to_text(token_list):
    """Pretty table of tokens (used by the CLI and GUI)."""
    lines = ['%-6s %-5s %-12s %s' % ('LINE', 'COL', 'TOKEN', 'LEXEME'),
             '-' * 45]
    for ttype, value, line, col in token_list:
        if ttype == 'STRING_LIT':
            value = '"%s"' % value.replace('\n', '\\n')
        lines.append('%-6d %-5d %-12s %s' % (line, col, ttype, value))
    lines.append('-' * 45)
    lines.append('Total tokens: %d' % len(token_list))
    return '\n'.join(lines)
