"""
PHASE 4: INTERMEDIATE CODE GENERATION  (Three-Address Code)

We translate the checked AST into THREE-ADDRESS CODE (TAC). Every TAC
instruction has at most one operator and at most three "addresses"
(two operands + one result), for example:

        t1 = b * c
        t2 = a + t1
        x = t2

TAC is machine-independent: it does not know about registers or the
target machine. We store each instruction as a QUADRUPLE:
        (op, arg1, arg2, result)

Temporaries are named t1, t2, ...   Labels are named L1, L2, ...

Arrays and struct fields are accessed through ADDRESSES:
        t1 = &a          (address of array a)
        t2 = i * 2       (index * element size)
        t3 = t1 + t2     (address of a[i])
        t4 = *t3         (load the value at that address)
        *t3 = 5          (store a value at that address)
"""

from . import ast_nodes as ast

BINARY_OPS = ('+', '-', '*', '/', '%', '<', '<=', '>', '>=', '==', '!=')


def fmt(v):
    """How an operand is printed."""
    if isinstance(v, bool):
        return 'true' if v else 'false'
    return str(v)


class Quad:
    """One three-address instruction: (op, arg1, arg2, result)."""

    def __init__(self, op, arg1=None, arg2=None, result=None):
        self.op = op
        self.arg1 = arg1
        self.arg2 = arg2
        self.result = result

    def __str__(self):
        op, a, b, r = self.op, fmt(self.arg1), fmt(self.arg2), self.result
        if op in BINARY_OPS:
            return '%s = %s %s %s' % (r, a, op, b)
        if op == 'assign':
            return '%s = %s' % (r, a)
        if op == 'neg':
            return '%s = -%s' % (r, a)
        if op == 'not':
            return '%s = !%s' % (r, a)
        if op == 'itof':
            return '%s = (float) %s' % (r, a)
        if op == 'addr':
            return '%s = &%s' % (r, a)
        if op == 'load':
            return '%s = *%s' % (r, a)
        if op == 'store':
            return '*%s = %s' % (a, b)
        if op == 'label':
            return '%s:' % r
        if op == 'goto':
            return 'goto %s' % r
        if op == 'iffalse':
            return 'ifFalse %s goto %s' % (a, r)
        if op == 'iftrue':
            return 'if %s goto %s' % (a, r)
        if op == 'param':
            return 'param %s' % a
        if op == 'call':
            if r is None:
                return 'call %s, %s' % (a, b)
            return '%s = call %s, %s' % (r, a, b)
        if op == 'return':
            return 'return' if self.arg1 is None else 'return %s' % a
        if op == 'print':
            return 'print %s' % a
        if op == 'prints':
            return 'print "%s"' % self.arg1.replace('\n', '\\n')
        if op == 'println':
            return 'print_newline'
        if op == 'halt':
            return 'halt'
        return '%s %s %s %s' % (op, a, b, r)


class IRFunction:
    def __init__(self, name, params, local_vars):
        self.name = name
        self.params = params            # IR names of parameters (in order)
        self.locals = local_vars        # IR name -> size (in words) of declared locals
        self.code = []                  # list of Quad

    def to_text(self):
        lines = ['function %s(%s):' % (self.name, ', '.join(self.params))]
        for q in self.code:
            if q.op == 'label':
                lines.append('  %s' % q)
            else:
                lines.append('      %s' % q)
        lines.append('end %s' % self.name)
        return '\n'.join(lines)


class IRProgram:
    def __init__(self):
        self.globals = {}               # IR name -> size of global variables
        self.functions = []             # list of IRFunction ('_start' is first)

    def to_text(self):
        parts = []
        if self.globals:
            parts.append('\n'.join('global %s[%d]' % (n, s) for n, s in self.globals.items()))
        for f in self.functions:
            parts.append(f.to_text())
        return '\n\n'.join(parts)

    def instruction_count(self):
        return sum(len([q for q in f.code if q.op != 'label']) for f in self.functions)


class IRGenerator:
    def __init__(self, analyzer):
        self.analyzer = analyzer
        self.temp_count = 0
        self.label_count = 0
        self.code = None
        self.loops = []                 # stack of (continue_label, break_label)

    def new_temp(self):
        self.temp_count += 1
        return 't%d' % self.temp_count

    def new_label(self):
        self.label_count += 1
        return 'L%d' % self.label_count

    def emit(self, op, arg1=None, arg2=None, result=None):
        self.code.append(Quad(op, arg1, arg2, result))

    # ------------------------------------------------------------ program --
    def generate(self, program):
        prog = IRProgram()

        # '_start' runs first: it initializes global variables, calls main()
        # and then stops the machine.
        start = IRFunction('_start', [], {})
        prog.functions.append(start)
        self.code = start.code
        for d in program.decls:
            if isinstance(d, ast.VarDecl):
                sym = d.symbol
                prog.globals[sym.ir_name] = self.analyzer.size_of(sym.type, sym.array_size)
                if d.init is not None:
                    value = self.gen_expr(d.init)
                    self.emit('assign', value, None, sym.ir_name)
        t = self.new_temp()
        self.emit('call', 'main', 0, t)
        self.emit('halt')

        for d in program.decls:
            if isinstance(d, ast.FuncDecl):
                prog.functions.append(self.gen_function(d))
            elif isinstance(d, ast.StructDecl):
                for m in d.members:
                    if isinstance(m, ast.FuncDecl):
                        prog.functions.append(self.gen_function(m))
        return prog

    def gen_function(self, d):
        fsym = d.symbol
        params = [s.ir_name for s in fsym.param_symbols]
        local_vars = {}
        for s in fsym.locals:
            local_vars[s.ir_name] = self.analyzer.size_of(s.type, s.array_size)
        func = IRFunction(fsym.ir_name, params, local_vars)
        self.code = func.code
        self.gen_stmt(d.body)
        # make sure every function ends with a return
        if not self.code or self.code[-1].op != 'return':
            if fsym.ret_type == 'void':
                self.emit('return')
            else:
                default = {'int': 0, 'float': 0.0, 'bool': False}[fsym.ret_type]
                self.emit('return', default)
        return func

    # --------------------------------------------------------- statements --
    def gen_stmt(self, s):
        if isinstance(s, ast.Block):
            for stmt in s.stmts:
                self.gen_stmt(stmt)

        elif isinstance(s, ast.VarDecl):
            if s.init is not None:
                value = self.gen_expr(s.init)
                self.emit('assign', value, None, s.symbol.ir_name)

        elif isinstance(s, ast.Assign):
            if isinstance(s.target, ast.Var):            # simple variable
                value = self.gen_expr(s.value)
                self.emit('assign', value, None, s.target.symbol.ir_name)
            else:                                        # array element or field
                address = self.gen_address(s.target)
                value = self.gen_expr(s.value)
                self.emit('store', address, value)

        elif isinstance(s, ast.If):
            else_label = self.new_label()
            cond = self.gen_expr(s.cond)
            self.emit('iffalse', cond, None, else_label)
            self.gen_stmt(s.then_stmt)
            if s.else_stmt is None:
                self.emit('label', result=else_label)
            else:
                end_label = self.new_label()
                self.emit('goto', result=end_label)
                self.emit('label', result=else_label)
                self.gen_stmt(s.else_stmt)
                self.emit('label', result=end_label)

        elif isinstance(s, ast.While):
            start_label = self.new_label()
            end_label = self.new_label()
            self.emit('label', result=start_label)
            cond = self.gen_expr(s.cond)
            self.emit('iffalse', cond, None, end_label)
            self.loops.append((start_label, end_label))
            self.gen_stmt(s.body)
            self.loops.pop()
            self.emit('goto', result=start_label)
            self.emit('label', result=end_label)

        elif isinstance(s, ast.For):
            start_label = self.new_label()
            continue_label = self.new_label()
            end_label = self.new_label()
            if s.init is not None:
                self.gen_stmt(s.init)
            self.emit('label', result=start_label)
            if s.cond is not None:
                cond = self.gen_expr(s.cond)
                self.emit('iffalse', cond, None, end_label)
            self.loops.append((continue_label, end_label))
            self.gen_stmt(s.body)
            self.loops.pop()
            self.emit('label', result=continue_label)
            if s.update is not None:
                self.gen_stmt(s.update)
            self.emit('goto', result=start_label)
            self.emit('label', result=end_label)

        elif isinstance(s, ast.Return):
            if s.value is None:
                self.emit('return')
            else:
                self.emit('return', self.gen_expr(s.value))

        elif isinstance(s, ast.Break):
            self.emit('goto', result=self.loops[-1][1])

        elif isinstance(s, ast.Continue):
            self.emit('goto', result=self.loops[-1][0])

        elif isinstance(s, ast.Print):
            for arg in s.args:
                if isinstance(arg, ast.StringLit):
                    self.emit('prints', arg.value)
                else:
                    self.emit('print', self.gen_expr(arg))
            self.emit('println')

        elif isinstance(s, ast.ExprStmt):
            self.gen_expr(s.expr)

    # -------------------------------------------------------- expressions --
    def gen_expr(self, e):
        """Generate code for an expression. Returns the operand that holds
        its value: a constant (5, 2.5, True) or a name (x, t3)."""
        if isinstance(e, (ast.IntLit, ast.FloatLit, ast.BoolLit)):
            return e.value

        if isinstance(e, ast.Var):
            return e.symbol.ir_name

        if isinstance(e, ast.This):
            return e.symbol.ir_name

        if isinstance(e, ast.Cast):
            value = self.gen_expr(e.expr)
            t = self.new_temp()
            self.emit('itof', value, None, t)
            return t

        if isinstance(e, ast.BinOp):
            if e.op in ('&&', '||'):
                return self.gen_short_circuit(e)
            left = self.gen_expr(e.left)
            right = self.gen_expr(e.right)
            t = self.new_temp()
            self.emit(e.op, left, right, t)
            return t

        if isinstance(e, ast.UnaryOp):
            value = self.gen_expr(e.operand)
            t = self.new_temp()
            self.emit('neg' if e.op == '-' else 'not', value, None, t)
            return t

        if isinstance(e, (ast.Index, ast.Field)):
            address = self.gen_address(e)
            t = self.new_temp()
            self.emit('load', address, None, t)
            return t

        if isinstance(e, ast.Call):
            args = [self.gen_expr(a) for a in e.args]   # evaluate all arguments first
            for a in args:
                self.emit('param', a)
            return self.gen_call(e.func, len(args))

        if isinstance(e, ast.MethodCall):
            obj_address = self.gen_address(e.obj)       # becomes the 'this' parameter
            args = [self.gen_expr(a) for a in e.args]
            self.emit('param', obj_address)
            for a in args:
                self.emit('param', a)
            return self.gen_call(e.func, len(args) + 1)

        raise Exception('IR: unknown expression %s' % e)

    def gen_call(self, fsym, n_args):
        if fsym.ret_type == 'void':
            self.emit('call', fsym.ir_name, n_args)
            return None
        t = self.new_temp()
        self.emit('call', fsym.ir_name, n_args, t)
        return t

    def gen_short_circuit(self, e):
        """a && b : if a is false we do NOT evaluate b (and the result is false).
           a || b : if a is true  we do NOT evaluate b (and the result is true)."""
        t = self.new_temp()
        end_label = self.new_label()
        left = self.gen_expr(e.left)
        self.emit('assign', left, None, t)
        self.emit('iffalse' if e.op == '&&' else 'iftrue', t, None, end_label)
        right = self.gen_expr(e.right)
        self.emit('assign', right, None, t)
        self.emit('label', result=end_label)
        return t

    def gen_address(self, e):
        """Generate code that computes the ADDRESS of an array, struct,
        array element or field. Returns the operand holding the address."""
        if isinstance(e, ast.Var):
            t = self.new_temp()
            self.emit('addr', e.symbol.ir_name, None, t)
            return t

        if isinstance(e, ast.This):
            return e.symbol.ir_name          # 'this' already holds an address

        if isinstance(e, ast.Field):
            base = self.gen_address(e.obj)
            t = self.new_temp()
            self.emit('+', base, e.field.offset, t)       # base + field offset
            return t

        if isinstance(e, ast.Index):
            base = self.gen_address(e.base)
            index = self.gen_expr(e.index)
            elem_size = self.analyzer.size_of(e.type)
            if elem_size != 1:
                scaled = self.new_temp()
                self.emit('*', index, elem_size, scaled)  # index * element size
                index = scaled
            t = self.new_temp()
            self.emit('+', base, index, t)
            return t

        raise Exception('IR: cannot take the address of %s' % e)
