"""
ast_nodes.py - The Abstract Syntax Tree (AST).

The parser (phase 2) builds a tree out of these classes. Every later phase
walks this tree. Each node remembers the source line it came from so we can
print good error messages.

Each class has:
    label()    -> short text shown in the printed tree
    children() -> list of child nodes (for printing the tree)
"""


class Node:
    line = 0

    def label(self):
        return self.__class__.__name__

    def children(self):
        return []


# ---------------------------------------------------------------- program --
class Program(Node):
    def __init__(self, decls):
        self.decls = decls              # list of StructDecl / FuncDecl / VarDecl
        self.line = 1

    def children(self):
        return self.decls


class StructDecl(Node):
    """struct Point { int x; int y; }   or   class Counter { ...fields + methods... }"""

    def __init__(self, name, members, is_class, line):
        self.name = name
        self.members = members          # list of VarDecl (fields) and FuncDecl (methods)
        self.is_class = is_class
        self.line = line

    def label(self):
        return '%s %s' % ('Class' if self.is_class else 'Struct', self.name)

    def children(self):
        return self.members


class FuncDecl(Node):
    def __init__(self, ret_type, name, params, body, line):
        self.ret_type = ret_type
        self.name = name
        self.params = params            # list of Param
        self.body = body                # Block
        self.line = line
        self.symbol = None              # filled in by the semantic analyzer

    def label(self):
        ps = ', '.join('%s %s' % (p.type, p.name) for p in self.params)
        return 'Function %s %s(%s)' % (self.ret_type, self.name, ps)

    def children(self):
        return [self.body]


class Param(Node):
    def __init__(self, type_, name, line):
        self.type = type_
        self.name = name
        self.line = line


class VarDecl(Node):
    """int x;   int x = 5;   int a[10];   Point p;"""

    def __init__(self, type_, name, array_size, init, line):
        self.type = type_
        self.name = name
        self.array_size = array_size    # None if not an array
        self.init = init                # initial value expression or None
        self.line = line
        self.symbol = None

    def label(self):
        arr = '[%d]' % self.array_size if self.array_size is not None else ''
        return 'VarDecl %s %s%s' % (self.type, self.name, arr)

    def children(self):
        return [self.init] if self.init is not None else []


# ------------------------------------------------------------- statements --
class Block(Node):
    def __init__(self, stmts, line):
        self.stmts = stmts
        self.line = line

    def children(self):
        return self.stmts


class Assign(Node):
    def __init__(self, target, value, line):
        self.target = target            # Var, Index or Field
        self.value = value
        self.line = line

    def label(self):
        return 'Assign ='

    def children(self):
        return [self.target, self.value]


class If(Node):
    def __init__(self, cond, then_stmt, else_stmt, line):
        self.cond = cond
        self.then_stmt = then_stmt
        self.else_stmt = else_stmt      # None if there is no else
        self.line = line

    def children(self):
        kids = [self.cond, self.then_stmt]
        if self.else_stmt is not None:
            kids.append(self.else_stmt)
        return kids


class While(Node):
    def __init__(self, cond, body, line):
        self.cond = cond
        self.body = body
        self.line = line

    def children(self):
        return [self.cond, self.body]


class For(Node):
    def __init__(self, init, cond, update, body, line):
        self.init = init                # VarDecl, Assign or None
        self.cond = cond                # expression or None
        self.update = update            # Assign or None
        self.body = body
        self.line = line

    def children(self):
        return [x for x in (self.init, self.cond, self.update, self.body) if x is not None]


class Return(Node):
    def __init__(self, value, line):
        self.value = value              # expression or None
        self.line = line

    def children(self):
        return [self.value] if self.value is not None else []


class Break(Node):
    def __init__(self, line):
        self.line = line


class Continue(Node):
    def __init__(self, line):
        self.line = line


class Print(Node):
    def __init__(self, args, line):
        self.args = args                # expressions and StringLit
        self.line = line

    def children(self):
        return self.args


class ExprStmt(Node):
    """An expression used as a statement, e.g. a function call:  foo(3);"""

    def __init__(self, expr, line):
        self.expr = expr
        self.line = line

    def children(self):
        return [self.expr]


# ------------------------------------------------------------ expressions --
# Every expression gets a .type attribute from the semantic analyzer.
class IntLit(Node):
    def __init__(self, value, line):
        self.value = value
        self.line = line

    def label(self):
        return 'Int %d' % self.value


class FloatLit(Node):
    def __init__(self, value, line):
        self.value = value
        self.line = line

    def label(self):
        return 'Float %s' % self.value


class BoolLit(Node):
    def __init__(self, value, line):
        self.value = value
        self.line = line

    def label(self):
        return 'Bool %s' % ('true' if self.value else 'false')


class StringLit(Node):
    """Only allowed inside print(...)"""

    def __init__(self, value, line):
        self.value = value
        self.line = line

    def label(self):
        return 'String "%s"' % self.value.replace('\n', '\\n')


class Var(Node):
    def __init__(self, name, line):
        self.name = name
        self.line = line
        self.symbol = None

    def label(self):
        return 'Var %s' % self.name


class This(Node):
    def __init__(self, line):
        self.line = line
        self.symbol = None


class BinOp(Node):
    def __init__(self, op, left, right, line):
        self.op = op
        self.left = left
        self.right = right
        self.line = line

    def label(self):
        return "BinOp '%s'" % self.op

    def children(self):
        return [self.left, self.right]


class UnaryOp(Node):
    def __init__(self, op, operand, line):
        self.op = op                    # '-' or '!'
        self.operand = operand
        self.line = line

    def label(self):
        return "UnaryOp '%s'" % self.op

    def children(self):
        return [self.operand]


class Index(Node):
    """Array element:  a[i]"""

    def __init__(self, base, index, line):
        self.base = base
        self.index = index
        self.line = line

    def label(self):
        return 'Index []'

    def children(self):
        return [self.base, self.index]


class Field(Node):
    """Struct/class field:  p.x"""

    def __init__(self, obj, name, line):
        self.obj = obj
        self.name = name
        self.line = line

    def label(self):
        return 'Field .%s' % self.name

    def children(self):
        return [self.obj]


class Call(Node):
    def __init__(self, name, args, line):
        self.name = name
        self.args = args
        self.line = line
        self.func = None                # FuncSymbol, set by semantic analyzer

    def label(self):
        return 'Call %s()' % self.name

    def children(self):
        return self.args


class MethodCall(Node):
    """obj.method(args)"""

    def __init__(self, obj, name, args, line):
        self.obj = obj
        self.name = name
        self.args = args
        self.line = line
        self.func = None

    def label(self):
        return 'MethodCall .%s()' % self.name

    def children(self):
        return [self.obj] + self.args


class Cast(Node):
    """Inserted by the SEMANTIC analyzer (not written by the user) when an
    int value is used where a float is expected (implicit conversion)."""

    def __init__(self, target_type, expr, line):
        self.target_type = target_type
        self.expr = expr
        self.line = line
        self.type = target_type

    def label(self):
        return 'Cast (%s)' % self.target_type

    def children(self):
        return [self.expr]


# ------------------------------------------------------------ tree print --
def tree_to_string(node):
    """Print the AST as an indented tree:
        Program
        ├── Function int main()
        │   └── Block
        ...
    """
    lines = [node.label()]

    def walk(n, prefix):
        kids = n.children()
        for i, child in enumerate(kids):
            last = (i == len(kids) - 1)
            lines.append(prefix + ('└── ' if last else '├── ') + child.label())
            walk(child, prefix + ('    ' if last else '│   '))

    walk(node, '')
    return '\n'.join(lines)
