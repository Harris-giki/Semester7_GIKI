"""
operations.py - How each operator computes its result.

Used in TWO places so they always agree:
  * the optimizer   (constant folding: computes 3 * 4 = 12 at compile time)
  * the NovaVM      (computes values when the program runs)
"""


def c_div(a, b):
    """Division like in C: int / int truncates towards zero (7 / 2 = 3, -7 / 2 = -3)."""
    if isinstance(a, int) and isinstance(b, int):
        q = abs(a) // abs(b)
        return q if (a >= 0) == (b >= 0) else -q
    return a / b


def c_mod(a, b):
    """Remainder like in C: a - b * (a / b)."""
    return a - b * c_div(a, b)


def binary_op(op, a, b):
    if op == '+':
        return a + b
    if op == '-':
        return a - b
    if op == '*':
        return a * b
    if op == '/':
        return c_div(a, b)          # may raise ZeroDivisionError
    if op == '%':
        return c_mod(a, b)
    if op == '<':
        return a < b
    if op == '<=':
        return a <= b
    if op == '>':
        return a > b
    if op == '>=':
        return a >= b
    if op == '==':
        return a == b
    if op == '!=':
        return a != b
    raise ValueError('unknown operator ' + op)


def unary_op(op, a):
    if op == 'neg':
        return -a
    if op == 'not':
        return not a
    if op == 'itof':
        return float(a)
    raise ValueError('unknown operator ' + op)
