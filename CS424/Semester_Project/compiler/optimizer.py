"""
PHASE 5: CODE OPTIMIZATION  (machine-independent, on the three-address code)

The optimizer makes the TAC smaller/faster WITHOUT changing what the
program prints. It runs these passes again and again until nothing
changes any more (a "fixed point"):

 1. Constant folding        t1 = 3 * 4          ->  t1 = 12
 2. Constant propagation    x = 5; t1 = x + 1   ->  t1 = 5 + 1  (then folded to 6)
 3. Copy propagation        y = x; t1 = y * 2   ->  t1 = x * 2
 4. Algebraic simplification  x + 0 -> x,  x * 1 -> x,  x / 1 -> x
 5. Strength reduction      x * 2  ->  x + x   (addition is cheaper than multiplication)
 6. Constant conditions     ifFalse true goto L  ->  (removed)
                            ifFalse false goto L ->  goto L
 7. Copy coalescing         t1 = a + b; x = t1  ->  x = a + b
 8. Dead code elimination   - assignments whose result is never used
                            - unreachable code after goto / return
                            - 'goto L' that jumps to the very next line
                            - labels that nobody jumps to

Passes 2 and 3 are LOCAL: they only work inside one BASIC BLOCK
(a straight piece of code with no labels in the middle). At every label we
forget what we knew, because control can arrive there from somewhere else.
"""

import re
from .ir_generator import Quad, BINARY_OPS
from .operations import binary_op, unary_op

UNARY_OPS = ('neg', 'not', 'itof')


def is_const(v):
    return isinstance(v, (int, float, bool))


def is_name(v):
    return isinstance(v, str)


def is_temp(v):
    return is_name(v) and re.fullmatch(r't\d+', v) is not None


def is_int(v, n):
    """True if v is exactly the int constant n (not a bool, not a float)."""
    return type(v) is int and v == n


def used_fields(q):
    """Which fields of the quad are READ (used) by the instruction."""
    if q.op in BINARY_OPS or q.op == 'store':
        return ['arg1', 'arg2']
    if q.op in UNARY_OPS or q.op in ('assign', 'load', 'param', 'print', 'iffalse', 'iftrue'):
        return ['arg1']
    if q.op == 'return' and q.arg1 is not None:
        return ['arg1']
    return []


def defined_name(q):
    """The variable WRITTEN by the instruction (or None)."""
    if q.op in BINARY_OPS or q.op in UNARY_OPS or q.op in ('assign', 'load', 'addr'):
        return q.result
    if q.op == 'call':
        return q.result
    return None


class Optimizer:
    def __init__(self, global_names):
        self.globals = set(global_names)
        self.stats = {}

    def count(self, what, n=1):
        self.stats[what] = self.stats.get(what, 0) + n

    def optimize(self, program):
        before = program.instruction_count()
        for func in program.functions:
            for _ in range(20):                     # repeat until nothing changes
                old = [str(q) for q in func.code]
                self.propagate_and_fold(func)
                self.coalesce_copies(func)
                self.remove_dead_assignments(func)
                self.remove_unreachable_code(func)
                self.remove_useless_jumps(func)
                self.remove_unused_labels(func)
                if [str(q) for q in func.code] == old:
                    break
        after = program.instruction_count()
        return program, self.report(before, after)

    # ------------------------------------------------------------------
    # Passes 1-6: propagation + folding + simplification (per basic block)
    # ------------------------------------------------------------------
    def propagate_and_fold(self, func):
        known = {}                  # variable -> constant or other variable
        new_code = []
        for q in func.code:
            if q.op == 'label':     # start of a new basic block: forget everything
                known = {}
                new_code.append(q)
                continue

            # (a) replace used variables by their known value
            for f in used_fields(q):
                v = getattr(q, f)
                if is_name(v) and v in known:
                    setattr(q, f, known[v])
                    self.count('constant/copy propagation')

            # (b) fold and simplify
            q = self.simplify(q)
            if q is None:
                continue

            # (c) remember what this instruction computed
            d = defined_name(q)
            if d is not None:
                known.pop(d, None)
                for k in [k for k, v in known.items() if v == d and is_name(v)]:
                    del known[k]        # they copied the OLD value of d
                if q.op == 'assign' and q.arg1 != d:
                    known[d] = q.arg1
            if q.op == 'call':
                # a function call may change global variables
                for k in [k for k, v in known.items() if k in self.globals or v in self.globals]:
                    del known[k]
            new_code.append(q)
        func.code = new_code

    def simplify(self, q):
        op, a, b = q.op, q.arg1, q.arg2

        if op in BINARY_OPS:
            # constant folding
            if is_const(a) and is_const(b):
                try:
                    value = binary_op(op, a, b)
                    self.count('constant folding')
                    return Quad('assign', value, None, q.result)
                except ZeroDivisionError:
                    return q        # leave it: the program will report the error at run time
            # algebraic simplification
            if op == '+' and is_int(b, 0):
                return self.simplified(q, a)
            if op == '+' and is_int(a, 0):
                return self.simplified(q, b)
            if op == '-' and is_int(b, 0):
                return self.simplified(q, a)
            if op == '*' and is_int(b, 1):
                return self.simplified(q, a)
            if op == '*' and is_int(a, 1):
                return self.simplified(q, b)
            if op == '/' and is_int(b, 1):
                return self.simplified(q, a)
            # strength reduction:  x * 2  ->  x + x
            if op == '*' and is_int(b, 2) and is_name(a):
                self.count('strength reduction')
                return Quad('+', a, a, q.result)
            if op == '*' and is_int(a, 2) and is_name(b):
                self.count('strength reduction')
                return Quad('+', b, b, q.result)
            return q

        if op in UNARY_OPS and is_const(a):
            self.count('constant folding')
            return Quad('assign', unary_op(op, a), None, q.result)

        # conditional jump on a constant
        if op in ('iffalse', 'iftrue') and is_const(a):
            self.count('constant condition')
            jump = (not a) if op == 'iffalse' else bool(a)
            if jump:
                return Quad('goto', result=q.result)
            return None             # never jumps -> delete

        return q

    def simplified(self, q, value):
        self.count('algebraic simplification')
        return Quad('assign', value, None, q.result)

    # ------------------------------------------------------------------
    # Pass 7: copy coalescing   t1 = a + b ; x = t1   ->   x = a + b
    # ------------------------------------------------------------------
    def coalesce_copies(self, func):
        uses = self.use_counts(func)
        code = func.code
        new_code = []
        i = 0
        while i < len(code):
            q = code[i]
            if i + 1 < len(code):
                nxt = code[i + 1]
                d = defined_name(q)
                if (d is not None and is_temp(d) and q.op != 'call'
                        and nxt.op == 'assign' and nxt.arg1 == d and uses.get(d, 0) == 1):
                    q.result = nxt.result
                    new_code.append(q)
                    self.count('copy coalescing')
                    i += 2
                    continue
            new_code.append(q)
            i += 1
        func.code = new_code

    def use_counts(self, func):
        uses = {}
        for q in func.code:
            for f in used_fields(q):
                v = getattr(q, f)
                if is_name(v):
                    uses[v] = uses.get(v, 0) + 1
        return uses

    # ------------------------------------------------------------------
    # Pass 8: dead code elimination
    # ------------------------------------------------------------------
    def remove_dead_assignments(self, func):
        """Remove 'x = ...' when x is never read anywhere in the function.
        Only for temporaries and local variables (globals may be read by
        other functions)."""
        uses = self.use_counts(func)
        new_code = []
        for q in func.code:
            d = defined_name(q)
            if d is not None and d not in uses and d not in self.globals:
                if q.op == 'call':
                    q.result = None         # keep the call (it may print), drop the result
                    self.count('dead code elimination')
                else:
                    self.count('dead code elimination')
                    continue
            new_code.append(q)
        func.code = new_code

    def remove_unreachable_code(self, func):
        """Code after goto/return/halt can never run (until the next label)."""
        new_code = []
        dead = False
        for q in func.code:
            if q.op == 'label':
                dead = False
            if dead:
                self.count('unreachable code removed')
                continue
            new_code.append(q)
            if q.op in ('goto', 'return', 'halt'):
                dead = True
        func.code = new_code

    def remove_useless_jumps(self, func):
        """'goto L' immediately followed by 'L:' does nothing."""
        code = func.code
        new_code = []
        for i, q in enumerate(code):
            if q.op == 'goto':
                j = i + 1
                following_labels = []
                while j < len(code) and code[j].op == 'label':
                    following_labels.append(code[j].result)
                    j += 1
                if q.result in following_labels:
                    self.count('useless jump removed')
                    continue
            new_code.append(q)
        func.code = new_code

    def remove_unused_labels(self, func):
        targets = set(q.result for q in func.code if q.op in ('goto', 'iffalse', 'iftrue'))
        new_code = []
        for q in func.code:
            if q.op == 'label' and q.result not in targets:
                continue            # (not counted: this just merges basic blocks)
            new_code.append(q)
        func.code = new_code

    # ------------------------------------------------------------------
    def report(self, before, after):
        lines = ['OPTIMIZATION REPORT', '-' * 40]
        if not self.stats:
            lines.append('(no optimizations were possible)')
        for name, n in sorted(self.stats.items()):
            lines.append('%-30s %d' % (name, n))
        lines.append('-' * 40)
        saved = before - after
        pct = (100.0 * saved / before) if before else 0
        lines.append('TAC instructions before: %d' % before)
        lines.append('TAC instructions after : %d' % after)
        lines.append('Removed: %d instructions (%.1f%%)' % (saved, pct))
        return '\n'.join(lines)
