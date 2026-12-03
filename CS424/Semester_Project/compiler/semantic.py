"""
PHASE 3: SEMANTIC ANALYZER

The parser only checks the FORM of the program (grammar). The semantic
analyzer checks the MEANING:

  * every variable / function / struct is declared before it is used
  * nothing is declared twice in the same scope
  * types match  (e.g. you cannot add a bool to an int, an 'if' condition
    must be bool, you cannot assign a float to an int ...)
  * functions are called with the right number and types of arguments
  * 'return' matches the function's return type
  * 'break' / 'continue' are only used inside loops
  * a 'main' function exists

It also builds the SYMBOL TABLE (with nested scopes) and decorates the AST:
every expression gets a .type and every variable use gets its .symbol.
These are used later by the intermediate code generator.

Types are represented as simple strings:
    'int', 'float', 'bool', 'void'   - basic types
    'Point'                          - a struct / class name
    'int[]', 'Point[]'               - arrays
"""

import re
from .errors import CompileError
from . import ast_nodes as ast

BASIC_TYPES = ('int', 'float', 'bool', 'void')
NUMERIC = ('int', 'float')


# ============================== symbols ===================================
class VarSymbol:
    def __init__(self, name, type_, kind, array_size=None):
        self.name = name
        self.type = type_               # element type for arrays
        self.kind = kind                # 'global', 'local', 'param'
        self.array_size = array_size    # None if not an array
        self.ir_name = name             # unique name used in intermediate code


class FuncSymbol:
    def __init__(self, name, ret_type, params, owner=None):
        self.name = name
        self.ret_type = ret_type
        self.params = params            # list of ast.Param
        self.owner = owner              # class name for methods, else None
        # methods become normal functions called  ClassName_method
        self.ir_name = name if owner is None else owner + '_' + name
        self.param_symbols = []         # VarSymbols of parameters ('this' first for methods)
        self.locals = []                # VarSymbols of local variables


class FieldInfo:
    def __init__(self, name, type_, array_size, offset):
        self.name = name
        self.type = type_
        self.array_size = array_size
        self.offset = offset            # position inside the struct (in memory words)


class StructInfo:
    def __init__(self, name, is_class):
        self.name = name
        self.is_class = is_class
        self.fields = {}                # name -> FieldInfo  (in declaration order)
        self.methods = {}               # name -> FuncSymbol
        self.size = 0                   # total size in memory words


class Scope:
    """One level of the symbol table. Scopes are linked to their parent."""

    def __init__(self, name, parent=None):
        self.name = name
        self.parent = parent
        self.symbols = {}

    def declare(self, sym, line):
        if sym.name in self.symbols:
            raise CompileError('Semantic', "'%s' is already declared in this scope" % sym.name, line)
        self.symbols[sym.name] = sym

    def lookup(self, name):
        scope = self
        while scope is not None:
            if name in scope.symbols:
                return scope.symbols[name]
            scope = scope.parent
        return None


def is_array(t):
    return t.endswith('[]')


def element_type(t):
    return t[:-2]


# ============================ the analyzer ================================
class SemanticAnalyzer:
    def __init__(self):
        self.structs = {}               # name -> StructInfo
        self.functions = {}             # name -> FuncSymbol
        self.global_scope = Scope('global')
        self.global_symbols = []        # VarSymbols of global variables (in order)
        self.table = []                 # rows for printing the symbol table
        self.warnings = []
        # state while checking a function
        self.current_func = None
        self.current_class = None
        self.loop_depth = 0
        self.has_return = False
        self.used_names = set()

    def error(self, msg, line):
        raise CompileError('Semantic', msg, line)

    # ------------------------------------------------------------ helpers --
    def size_of(self, type_, array_size=None):
        """Size of a type in memory words (every int/float/bool = 1 word)."""
        if type_ in self.structs:
            size = self.structs[type_].size
        else:
            size = 1
        if array_size is not None:
            size = size * array_size
        return size

    def check_type_exists(self, type_, line):
        if type_ not in BASIC_TYPES and type_ not in self.structs:
            self.error("unknown type '%s'" % type_, line)

    def unique_name(self, name):
        """Give every variable in a function a unique name for the IR.
        (An inner-block 'x' that shadows an outer 'x' becomes 'x_1'.)
        Names like t1, t2 are reserved for compiler temporaries."""
        candidate = name
        n = 1
        while candidate in self.used_names or re.fullmatch(r't\d+', candidate):
            candidate = '%s_%d' % (name, n)
            n += 1
        self.used_names.add(candidate)
        return candidate

    def add_row(self, scope, sym, kind):
        t = sym.type + ('[%d]' % sym.array_size if sym.array_size is not None else '')
        self.table.append((scope, sym.name, kind, t, self.size_of(sym.type, sym.array_size), sym.ir_name))

    def check_and_coerce(self, expr, scope, target_type, line, what):
        """Type-check expr, then make sure it fits in target_type."""
        self.check_expr(expr, scope)
        return self.coerce(expr, target_type, line, what)

    def coerce(self, expr, target_type, line, what):
        """Check that 'expr' can be stored in 'target_type'.
        int -> float is allowed: we wrap the expression in a Cast node."""
        if expr.type == target_type:
            return expr
        if target_type == 'float' and expr.type == 'int':
            return ast.Cast('float', expr, line)
        self.error("type mismatch in %s: expected '%s' but got '%s'" % (what, target_type, expr.type), line)

    # ---------------------------------------------------------- main entry --
    def analyze(self, program):
        # Pass 1: structs and classes (their fields and sizes)
        for d in program.decls:
            if isinstance(d, ast.StructDecl):
                self.declare_struct(d)

        # Pass 2: function and method signatures (so functions can call
        # functions defined later in the file, and recursion works)
        for d in program.decls:
            if isinstance(d, ast.FuncDecl):
                if d.name in self.functions:
                    self.error("function '%s' is already defined" % d.name, d.line)
                d.symbol = self.make_func_symbol(d, None)
                self.functions[d.name] = d.symbol
            elif isinstance(d, ast.StructDecl):
                info = self.structs[d.name]
                for m in d.members:
                    if isinstance(m, ast.FuncDecl):
                        if m.name in info.methods:
                            self.error("method '%s' is already defined in '%s'" % (m.name, d.name), m.line)
                        m.symbol = self.make_func_symbol(m, d.name)
                        info.methods[m.name] = m.symbol

        # names of all globals (locals must not reuse them in the IR)
        self.global_ir_names = set()
        for d in program.decls:
            if isinstance(d, ast.VarDecl):
                self.global_ir_names.add(d.name if not re.fullmatch(r't\d+', d.name) else d.name + '_g')

        # Pass 3: global variables and function bodies, in source order
        for d in program.decls:
            if isinstance(d, ast.VarDecl):
                self.declare_global(d)
            elif isinstance(d, ast.FuncDecl):
                self.check_function(d)
            elif isinstance(d, ast.StructDecl):
                for m in d.members:
                    if isinstance(m, ast.FuncDecl):
                        self.current_class = d.name
                        self.check_function(m)
                        self.current_class = None

        # The program must have:  int main()
        main = self.functions.get('main')
        if main is None:
            self.error("no 'main' function found", None)
        if main.ret_type != 'int' or main.params:
            self.error("'main' must be declared as 'int main()'", None)

    # -------------------------------------------------------- declarations --
    def declare_struct(self, d):
        if d.name in self.structs or d.name in BASIC_TYPES:
            self.error("type '%s' is already defined" % d.name, d.line)
        info = StructInfo(d.name, d.is_class)
        offset = 0
        for m in d.members:
            if isinstance(m, ast.VarDecl):
                if m.name in info.fields:
                    self.error("field '%s' is declared twice in '%s'" % (m.name, d.name), m.line)
                if m.init is not None:
                    self.error("field '%s' cannot have an initial value" % m.name, m.line)
                if m.type == 'void':
                    self.error("field '%s' cannot be void" % m.name, m.line)
                if m.type == d.name:
                    self.error("struct '%s' cannot contain itself" % d.name, m.line)
                self.check_type_exists(m.type, m.line)
                info.fields[m.name] = FieldInfo(m.name, m.type, m.array_size, offset)
                offset += self.size_of(m.type, m.array_size)
            elif not d.is_class:
                self.error("struct '%s' cannot have methods (use 'class' instead)" % d.name, m.line)
        info.size = offset
        self.structs[d.name] = info

    def make_func_symbol(self, d, owner):
        if d.ret_type not in BASIC_TYPES:
            self.error("functions can only return int, float, bool or void", d.line)
        for prm in d.params:
            if prm.type not in ('int', 'float', 'bool'):
                self.error("parameter '%s' must be int, float or bool" % prm.name, prm.line)
        return FuncSymbol(d.name, d.ret_type, d.params, owner)

    def declare_global(self, d):
        self.check_var_decl(d)
        sym = VarSymbol(d.name, d.type, 'global', d.array_size)
        if re.fullmatch(r't\d+', d.name):
            sym.ir_name = d.name + '_g'
        if d.init is not None:
            self.used_names = set()
            self.current_func = None
            d.init = self.check_and_coerce(d.init, self.global_scope, d.type, d.line, 'initialization')
        self.global_scope.declare(sym, d.line)
        self.global_symbols.append(sym)
        d.symbol = sym
        self.add_row('global', sym, 'global var')

    def check_var_decl(self, d):
        if d.type == 'void':
            self.error("variable '%s' cannot be void" % d.name, d.line)
        self.check_type_exists(d.type, d.line)
        if d.array_size is not None and d.array_size <= 0:
            self.error("array '%s' must have a positive size" % d.name, d.line)
        if d.init is not None and d.type in self.structs:
            self.error("a struct variable cannot have an initial value", d.line)

    # ------------------------------------------------------------ functions --
    def check_function(self, d):
        fsym = d.symbol
        self.current_func = fsym
        self.has_return = False
        self.loop_depth = 0
        self.used_names = set(self.global_ir_names)
        scope_name = fsym.ir_name
        scope = Scope(scope_name, self.global_scope)
        self.table.append((fsym.owner or 'global', d.name, 'method' if fsym.owner else 'function', d.ret_type, '-', fsym.ir_name))

        if fsym.owner is not None:              # methods get a hidden 'this' parameter
            this_sym = VarSymbol('this', fsym.owner, 'param')
            this_sym.ir_name = self.unique_name('this')
            scope.declare(this_sym, d.line)
            fsym.param_symbols.append(this_sym)

        for prm in d.params:
            sym = VarSymbol(prm.name, prm.type, 'param')
            sym.ir_name = self.unique_name(prm.name)
            scope.declare(sym, prm.line)
            fsym.param_symbols.append(sym)
            self.add_row(scope_name, sym, 'param')


        # the body shares the scope of the parameters
        for stmt in d.body.stmts:
            self.check_stmt(stmt, scope)

        if fsym.ret_type != 'void' and not self.has_return:
            self.error("function '%s' must return a value of type '%s'" % (d.name, fsym.ret_type), d.line)
        self.current_func = None

    # ----------------------------------------------------------- statements --
    def check_stmt(self, s, scope):
        if isinstance(s, ast.VarDecl):
            self.check_var_decl(s)
            if s.init is not None:
                s.init = self.check_and_coerce(s.init, scope, s.type, s.line, 'initialization')
            sym = VarSymbol(s.name, s.type, 'local', s.array_size)
            sym.ir_name = self.unique_name(s.name)
            scope.declare(sym, s.line)
            self.current_func.locals.append(sym)
            s.symbol = sym
            self.add_row(scope.name, sym, 'local var')

        elif isinstance(s, ast.Assign):
            if not isinstance(s.target, (ast.Var, ast.Index, ast.Field)):
                self.error('left side of = must be a variable, array element or field', s.line)
            target_type = self.check_expr(s.target, scope)
            if target_type not in ('int', 'float', 'bool'):
                self.error("cannot assign to a whole %s ('%s')"
                           % ('array' if is_array(target_type) else 'struct', target_type), s.line)
            s.value = self.check_and_coerce(s.value, scope, target_type, s.line, 'assignment')

        elif isinstance(s, ast.If):
            self.check_condition(s.cond, scope, 'if')
            self.check_stmt_in_new_scope(s.then_stmt, scope)
            if s.else_stmt is not None:
                self.check_stmt_in_new_scope(s.else_stmt, scope)

        elif isinstance(s, ast.While):
            self.check_condition(s.cond, scope, 'while')
            self.loop_depth += 1
            self.check_stmt_in_new_scope(s.body, scope)
            self.loop_depth -= 1

        elif isinstance(s, ast.For):
            for_scope = Scope(scope.name, scope)      # the loop variable lives here
            if s.init is not None:
                self.check_stmt(s.init, for_scope)
            if s.cond is not None:
                self.check_condition(s.cond, for_scope, 'for')
            if s.update is not None:
                self.check_stmt(s.update, for_scope)
            self.loop_depth += 1
            self.check_stmt_in_new_scope(s.body, for_scope)
            self.loop_depth -= 1

        elif isinstance(s, ast.Return):
            ret = self.current_func.ret_type
            if s.value is None:
                if ret != 'void':
                    self.error("function must return a value of type '%s'" % ret, s.line)
            else:
                if ret == 'void':
                    self.error('a void function cannot return a value', s.line)
                s.value = self.check_and_coerce(s.value, scope, ret, s.line, 'return')
            self.has_return = True

        elif isinstance(s, (ast.Break, ast.Continue)):
            if self.loop_depth == 0:
                word = 'break' if isinstance(s, ast.Break) else 'continue'
                self.error("'%s' used outside of a loop" % word, s.line)

        elif isinstance(s, ast.Print):
            for arg in s.args:
                if isinstance(arg, ast.StringLit):
                    continue
                t = self.check_expr(arg, scope)
                if t not in ('int', 'float', 'bool'):
                    self.error("cannot print a value of type '%s'" % t, s.line)

        elif isinstance(s, ast.ExprStmt):
            self.check_expr(s.expr, scope)
            if not isinstance(s.expr, (ast.Call, ast.MethodCall)):
                self.warnings.append('Warning (line %d): expression result is not used' % s.line)

        elif isinstance(s, ast.Block):
            block_scope = Scope(scope.name, scope)
            for stmt in s.stmts:
                self.check_stmt(stmt, block_scope)

    def check_stmt_in_new_scope(self, s, scope):
        self.check_stmt(s, Scope(scope.name, scope))

    def check_condition(self, cond, scope, where):
        t = self.check_expr(cond, scope)
        if t != 'bool':
            self.error("condition of '%s' must be bool, got '%s'" % (where, t), cond.line)

    # ---------------------------------------------------------- expressions --
    def check_expr(self, e, scope):
        """Find the type of expression e, store it in e.type and return it."""
        e.type = self.expr_type(e, scope)
        return e.type

    def expr_type(self, e, scope):
        if isinstance(e, ast.IntLit):
            return 'int'
        if isinstance(e, ast.FloatLit):
            return 'float'
        if isinstance(e, ast.BoolLit):
            return 'bool'
        if isinstance(e, ast.StringLit):
            self.error('strings can only be used inside print()', e.line)

        if isinstance(e, ast.Var):
            sym = scope.lookup(e.name)
            if sym is None or sym.name == 'this':
                self.error("undeclared variable '%s'" % e.name, e.line)
            e.symbol = sym
            e.array_size = sym.array_size
            return sym.type + '[]' if sym.array_size is not None else sym.type

        if isinstance(e, ast.This):
            if self.current_class is None:
                self.error("'this' can only be used inside a class method", e.line)
            e.symbol = scope.lookup('this')
            return self.current_class

        if isinstance(e, ast.BinOp):
            lt = self.check_expr(e.left, scope)
            rt = self.check_expr(e.right, scope)
            op = e.op
            if op in ('+', '-', '*', '/'):
                if lt not in NUMERIC or rt not in NUMERIC:
                    self.error("operator '%s' needs numbers, got '%s' and '%s'" % (op, lt, rt), e.line)
                return 'float' if 'float' in (lt, rt) else 'int'
            if op == '%':
                if lt != 'int' or rt != 'int':
                    self.error("operator '%%' needs two ints, got '%s' and '%s'" % (lt, rt), e.line)
                return 'int'
            if op in ('<', '<=', '>', '>='):
                if lt not in NUMERIC or rt not in NUMERIC:
                    self.error("operator '%s' needs numbers, got '%s' and '%s'" % (op, lt, rt), e.line)
                return 'bool'
            if op in ('==', '!='):
                ok = (lt in NUMERIC and rt in NUMERIC) or (lt == 'bool' and rt == 'bool')
                if not ok:
                    self.error("cannot compare '%s' with '%s'" % (lt, rt), e.line)
                return 'bool'
            if op in ('&&', '||'):
                if lt != 'bool' or rt != 'bool':
                    self.error("operator '%s' needs bool operands, got '%s' and '%s'" % (op, lt, rt), e.line)
                return 'bool'

        if isinstance(e, ast.UnaryOp):
            t = self.check_expr(e.operand, scope)
            if e.op == '-':
                if t not in NUMERIC:
                    self.error("unary '-' needs a number, got '%s'" % t, e.line)
                return t
            if t != 'bool':
                self.error("operator '!' needs a bool, got '%s'" % t, e.line)
            return 'bool'

        if isinstance(e, ast.Index):
            bt = self.check_expr(e.base, scope)
            if not is_array(bt):
                self.error("'%s' is not an array, it cannot be indexed" % bt, e.line)
            it = self.check_expr(e.index, scope)
            if it != 'int':
                self.error("array index must be int, got '%s'" % it, e.line)
            size = getattr(e.base, 'array_size', None)
            if isinstance(e.index, ast.IntLit) and size is not None:
                if e.index.value < 0 or e.index.value >= size:
                    self.error('array index %d is out of bounds (size %d)' % (e.index.value, size), e.line)
            return element_type(bt)

        if isinstance(e, ast.Field):
            ot = self.check_expr(e.obj, scope)
            if ot not in self.structs:
                self.error("'%s' is not a struct, it has no field '%s'" % (ot, e.name), e.line)
            info = self.structs[ot]
            if e.name not in info.fields:
                self.error("'%s' has no field named '%s'" % (ot, e.name), e.line)
            field = info.fields[e.name]
            e.field = field
            e.array_size = field.array_size
            return field.type + '[]' if field.array_size is not None else field.type

        if isinstance(e, ast.Call):
            fsym = self.functions.get(e.name)
            if fsym is None:
                self.error("undeclared function '%s'" % e.name, e.line)
            e.func = fsym
            self.check_args(e, fsym, scope)
            return fsym.ret_type

        if isinstance(e, ast.MethodCall):
            ot = self.check_expr(e.obj, scope)
            if ot not in self.structs or not self.structs[ot].is_class:
                self.error("'%s' is not a class, it has no method '%s'" % (ot, e.name), e.line)
            info = self.structs[ot]
            if e.name not in info.methods:
                self.error("class '%s' has no method '%s'" % (ot, e.name), e.line)
            msym = info.methods[e.name]
            e.func = msym
            self.check_args(e, msym, scope)
            return msym.ret_type

        if isinstance(e, ast.Cast):
            return e.target_type

        self.error('unknown expression', e.line)

    def check_args(self, call, fsym, scope):
        if len(call.args) != len(fsym.params):
            self.error("'%s' expects %d argument(s) but got %d"
                       % (fsym.name, len(fsym.params), len(call.args)), call.line)
        for i, (arg, prm) in enumerate(zip(call.args, fsym.params)):
            self.check_expr(arg, scope)
            call.args[i] = self.coerce(arg, prm.type, call.line, "argument '%s' of '%s'" % (prm.name, fsym.name))

    # ------------------------------------------------------------ printing --
    def table_to_text(self):
        lines = ['SYMBOL TABLE',
                 '%-14s %-12s %-11s %-10s %-5s %s' % ('SCOPE', 'NAME', 'KIND', 'TYPE', 'SIZE', 'IR NAME'),
                 '-' * 66]
        for scope, name, kind, t, size, ir_name in self.table:
            lines.append('%-14s %-12s %-11s %-10s %-5s %s' % (scope, name, kind, t, size, ir_name))
        if self.structs:
            lines.append('')
            lines.append('STRUCTS / CLASSES (memory layout)')
            lines.append('-' * 66)
            for info in self.structs.values():
                kind = 'class' if info.is_class else 'struct'
                lines.append('%s %s  (size = %d words)' % (kind, info.name, info.size))
                for f in info.fields.values():
                    arr = '[%d]' % f.array_size if f.array_size is not None else ''
                    lines.append('    offset %-3d %s %s%s' % (f.offset, f.type, f.name, arr))
                for m in info.methods.values():
                    lines.append('    method     %s %s()  -> compiled as %s(this, ...)' % (m.ret_type, m.name, m.ir_name))
        lines.append('')
        lines.append('Semantic analysis passed: no errors.')
        for w in self.warnings:
            lines.append(w)
        return '\n'.join(lines)
