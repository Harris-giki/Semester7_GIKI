"""
PHASE 2: SYNTAX ANALYZER  (built with PLY's "yacc" tool)

The parser takes the tokens from the lexer and checks that they follow the
GRAMMAR of NovaC. While parsing, it builds the Abstract Syntax Tree (AST).

How PLY yacc works:
  * Every function named p_something is a grammar rule.
  * The docstring of the function IS the grammar rule (BNF form).
  * p[1], p[2], ... are the values of the symbols on the right side.
  * We put the result (an AST node) in p[0].
  * PLY builds an LALR(1) parsing table from these rules (bottom-up,
    shift-reduce parsing - the same algorithm as the classic Yacc tool).
"""

import ply.yacc as yacc
from .lexer import tokens, build_lexer          # PLY needs the 'tokens' list here
from .errors import CompileError
from . import ast_nodes as ast

# ---------------------------------------------------------------------------
# Operator precedence (lowest first). This removes ambiguity in rules like
#     expr : expr PLUS expr | expr TIMES expr
# IFX/ELSE solve the "dangling else" problem: an 'else' belongs to the
# nearest 'if'.
# ---------------------------------------------------------------------------
precedence = (
    ('nonassoc', 'IFX'),
    ('nonassoc', 'ELSE'),
    ('left', 'OR'),
    ('left', 'AND'),
    ('left', 'EQ', 'NE'),
    ('left', 'LT', 'LE', 'GT', 'GE'),
    ('left', 'PLUS', 'MINUS'),
    ('left', 'TIMES', 'DIVIDE', 'MOD'),
    ('right', 'UMINUS', 'NOT'),
)

start = 'program'


# =========================== program structure ============================
def p_program(p):
    'program : decl_list'
    p[0] = ast.Program(p[1])


def p_decl_list(p):
    '''decl_list : decl_list decl
                 | decl'''
    if len(p) == 3:
        p[0] = p[1] + [p[2]]
    else:
        p[0] = [p[1]]


def p_decl(p):
    '''decl : var_decl
            | func_decl
            | struct_decl'''
    p[0] = p[1]


def p_type(p):
    '''type : INT
            | FLOAT
            | BOOL
            | VOID
            | ID'''
    p[0] = p[1]          # a type is just its name, e.g. 'int' or 'Point'


# ============================== declarations ==============================
def p_var_decl(p):
    'var_decl : type ID SEMI'
    p[0] = ast.VarDecl(p[1], p[2], None, None, p.lineno(2))


def p_var_decl_init(p):
    'var_decl : type ID ASSIGN expr SEMI'
    p[0] = ast.VarDecl(p[1], p[2], None, p[4], p.lineno(2))


def p_var_decl_array(p):
    'var_decl : type ID LBRACKET INT_LIT RBRACKET SEMI'
    p[0] = ast.VarDecl(p[1], p[2], p[4], None, p.lineno(2))


def p_func_decl(p):
    'func_decl : type ID LPAREN params RPAREN block'
    p[0] = ast.FuncDecl(p[1], p[2], p[4], p[6], p.lineno(2))


def p_params(p):
    '''params : param_list
              | empty'''
    p[0] = p[1] if p[1] is not None else []


def p_param_list(p):
    '''param_list : param_list COMMA param
                  | param'''
    if len(p) == 4:
        p[0] = p[1] + [p[3]]
    else:
        p[0] = [p[1]]


def p_param(p):
    'param : type ID'
    p[0] = ast.Param(p[1], p[2], p.lineno(2))


def p_struct_decl(p):
    '''struct_decl : STRUCT ID LBRACE member_list RBRACE opt_semi
                   | CLASS ID LBRACE member_list RBRACE opt_semi'''
    p[0] = ast.StructDecl(p[2], p[4], p[1] == 'class', p.lineno(1))


def p_member_list(p):
    '''member_list : member_list var_decl
                   | member_list func_decl
                   | empty'''
    if len(p) == 3:
        p[0] = p[1] + [p[2]]
    else:
        p[0] = []


def p_opt_semi(p):
    '''opt_semi : SEMI
                | empty'''
    p[0] = None


# =============================== statements ===============================
def p_block(p):
    'block : LBRACE stmt_list RBRACE'
    p[0] = ast.Block(p[2], p.lineno(1))


def p_stmt_list(p):
    '''stmt_list : stmt_list statement
                 | empty'''
    if len(p) == 3:
        p[0] = p[1] + [p[2]]
    else:
        p[0] = []


def p_statement(p):
    '''statement : var_decl
                 | assign_stmt
                 | if_stmt
                 | while_stmt
                 | for_stmt
                 | return_stmt
                 | break_stmt
                 | continue_stmt
                 | print_stmt
                 | expr_stmt
                 | block'''
    p[0] = p[1]


def p_assign_stmt(p):
    'assign_stmt : assignment SEMI'
    p[0] = p[1]


def p_assignment(p):
    'assignment : postfix ASSIGN expr'
    p[0] = ast.Assign(p[1], p[3], p.lineno(2))


def p_if_stmt(p):
    'if_stmt : IF LPAREN expr RPAREN statement %prec IFX'
    p[0] = ast.If(p[3], p[5], None, p.lineno(1))


def p_if_else_stmt(p):
    'if_stmt : IF LPAREN expr RPAREN statement ELSE statement'
    p[0] = ast.If(p[3], p[5], p[7], p.lineno(1))


def p_while_stmt(p):
    'while_stmt : WHILE LPAREN expr RPAREN statement'
    p[0] = ast.While(p[3], p[5], p.lineno(1))


def p_for_stmt(p):
    'for_stmt : FOR LPAREN for_init SEMI opt_expr SEMI for_update RPAREN statement'
    p[0] = ast.For(p[3], p[5], p[7], p[9], p.lineno(1))


def p_for_init(p):
    '''for_init : type ID ASSIGN expr
                | assignment
                | empty'''
    if len(p) == 5:
        p[0] = ast.VarDecl(p[1], p[2], None, p[4], p.lineno(2))
    else:
        p[0] = p[1]


def p_for_update(p):
    '''for_update : assignment
                  | empty'''
    p[0] = p[1]


def p_opt_expr(p):
    '''opt_expr : expr
                | empty'''
    p[0] = p[1]


def p_return_stmt(p):
    '''return_stmt : RETURN expr SEMI
                   | RETURN SEMI'''
    value = p[2] if len(p) == 4 else None
    p[0] = ast.Return(value, p.lineno(1))


def p_break_stmt(p):
    'break_stmt : BREAK SEMI'
    p[0] = ast.Break(p.lineno(1))


def p_continue_stmt(p):
    'continue_stmt : CONTINUE SEMI'
    p[0] = ast.Continue(p.lineno(1))


def p_print_stmt(p):
    'print_stmt : PRINT LPAREN print_args RPAREN SEMI'
    p[0] = ast.Print(p[3], p.lineno(1))


def p_print_args(p):
    '''print_args : print_arg_list
                  | empty'''
    p[0] = p[1] if p[1] is not None else []


def p_print_arg_list(p):
    '''print_arg_list : print_arg_list COMMA print_arg
                      | print_arg'''
    if len(p) == 4:
        p[0] = p[1] + [p[3]]
    else:
        p[0] = [p[1]]


def p_print_arg_string(p):
    'print_arg : STRING_LIT'
    p[0] = ast.StringLit(p[1], p.lineno(1))


def p_print_arg_expr(p):
    'print_arg : expr'
    p[0] = p[1]


def p_expr_stmt(p):
    'expr_stmt : expr SEMI'
    p[0] = ast.ExprStmt(p[1], p[1].line)


# ============================== expressions ===============================
def p_expr_binary(p):
    '''expr : expr PLUS expr
            | expr MINUS expr
            | expr TIMES expr
            | expr DIVIDE expr
            | expr MOD expr
            | expr LT expr
            | expr LE expr
            | expr GT expr
            | expr GE expr
            | expr EQ expr
            | expr NE expr
            | expr AND expr
            | expr OR expr'''
    p[0] = ast.BinOp(p[2], p[1], p[3], p.lineno(2))


def p_expr_unary(p):
    '''expr : MINUS expr %prec UMINUS
            | NOT expr'''
    p[0] = ast.UnaryOp(p[1], p[2], p.lineno(1))


def p_expr_postfix(p):
    'expr : postfix'
    p[0] = p[1]


def p_postfix_primary(p):
    'postfix : primary'
    p[0] = p[1]


def p_postfix_index(p):
    'postfix : postfix LBRACKET expr RBRACKET'
    p[0] = ast.Index(p[1], p[3], p.lineno(2))


def p_postfix_field(p):
    'postfix : postfix DOT ID'
    p[0] = ast.Field(p[1], p[3], p.lineno(2))


def p_postfix_method(p):
    'postfix : postfix DOT ID LPAREN args RPAREN'
    p[0] = ast.MethodCall(p[1], p[3], p[5], p.lineno(2))


def p_primary_id(p):
    'primary : ID'
    p[0] = ast.Var(p[1], p.lineno(1))


def p_primary_call(p):
    'primary : ID LPAREN args RPAREN'
    p[0] = ast.Call(p[1], p[3], p.lineno(1))


def p_primary_int(p):
    'primary : INT_LIT'
    p[0] = ast.IntLit(p[1], p.lineno(1))


def p_primary_float(p):
    'primary : FLOAT_LIT'
    p[0] = ast.FloatLit(p[1], p.lineno(1))


def p_primary_bool(p):
    '''primary : TRUE
               | FALSE'''
    p[0] = ast.BoolLit(p[1] == 'true', p.lineno(1))


def p_primary_this(p):
    'primary : THIS'
    p[0] = ast.This(p.lineno(1))


def p_primary_group(p):
    'primary : LPAREN expr RPAREN'
    p[0] = p[2]


def p_args(p):
    '''args : arg_list
            | empty'''
    p[0] = p[1] if p[1] is not None else []


def p_arg_list(p):
    '''arg_list : arg_list COMMA expr
                | expr'''
    if len(p) == 4:
        p[0] = p[1] + [p[3]]
    else:
        p[0] = [p[1]]


def p_empty(p):
    'empty :'
    p[0] = None


# =============================== errors ===================================
def p_error(tok):
    if tok is None:
        raise CompileError('Syntax', "unexpected end of file (missing '}' or ';' ?)")
    raise CompileError('Syntax', "unexpected token '%s' (%s)" % (tok.value, tok.type), tok.lineno)


# Build the LALR(1) parser only once and reuse it.
_parser = None


def get_parser():
    global _parser
    if _parser is None:
        # write_tables=False -> do not create the parsetab.py cache file
        _parser = yacc.yacc(debug=False, write_tables=False)
    return _parser


def parse(source):
    """Source code (string) -> AST (ast.Program)."""
    return get_parser().parse(source, lexer=build_lexer())
