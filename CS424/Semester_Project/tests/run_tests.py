"""
run_tests.py - Automatic tests for the NovaC compiler.

Run from the project folder:
    python tests/run_tests.py

1. Every example program is compiled WITH and WITHOUT the optimizer and
   the outputs are compared with the expected output. (This proves the
   optimizer does not change what the program does.)
2. A list of wrong programs is compiled and we check that the right phase
   reports the error.
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, ROOT)

from compiler.driver import compile_source   # noqa: E402

EXPECTED = {
    '01_factorial.nc': """factorial(1) = 1
factorial(2) = 2
factorial(3) = 6
factorial(4) = 24
factorial(5) = 120
factorial(6) = 720
fib(10) = 55""",
    '02_arrays_sorting.nc': """Before sorting:
  data[0] = 42
  data[1] = 7
  data[2] = 19
  data[3] = 3
  data[4] = 88
  data[5] = 21
  data[6] = 1
  data[7] = 56
After sorting:
  data[0] = 1
  data[1] = 3
  data[2] = 7
  data[3] = 19
  data[4] = 21
  data[5] = 42
  data[6] = 56
  data[7] = 88
Sum = 237
Average = 29.625""",
    '03_structs_classes.nc': """p = (3, 4)
squared distance from origin = 25
path[0] = (0, 0)
path[1] = (1, 1)
path[2] = (2, 4)
withdraw 1000 ok? false
withdraw 100 ok? true
account 1001 balance = 650.5
counter = 7, history[3] = 30""",
    '04_optimization_demo.nc': """a = 42, b = 42, y = 7
compute(3) = 60""",
    '05_primes_control.nc': """prime #1: 2
prime #2: 3
prime #3: 5
prime #4: 7
prime #5: 11
prime #6: 13
prime #7: 17
prime #8: 19
gcd(84, 36) = 12
short-circuit && worked
short-circuit || worked
-7 / 2 = -3, -7 % 2 = -1, 7.0 / 2 = 3.5""",
    '06_students_matrix.nc': None,       # checked only for "same output with/without optimizer"
}

# (program, phase that must report the error)
ERROR_CASES = [
    ('int main() { int x = 5 @ 3; return 0; }', 'Lexical'),
    ('int main() { int 2abc = 1; return 0; }', 'Lexical'),
    ('int main() { print("hello); return 0; }', 'Lexical'),
    ('int main() { /* never closed  return 0; }', 'Lexical'),
    ('int main() { int x = 5 print(x); return 0; }', 'Syntax'),
    ('int main() { if x > 3 { } return 0; }', 'Syntax'),
    ('int main() { return 0; ', 'Syntax'),
    ('int main() { x = 5; return 0; }', 'Semantic'),                       # undeclared
    ('int main() { int x; int x; return 0; }', 'Semantic'),                # declared twice
    ('int main() { int x = true; return 0; }', 'Semantic'),                # type mismatch
    ('int main() { float f = 2.5; int i = f; return 0; }', 'Semantic'),    # float -> int
    ('int main() { if (1) { } return 0; }', 'Semantic'),                   # condition not bool
    ('int f(int a) { return a; } int main() { return f(1, 2); }', 'Semantic'),  # arg count
    ('int f() { } int main() { return 0; }', 'Semantic'),                  # missing return
    ('void f() { return 1; } int main() { return 0; }', 'Semantic'),       # void returns value
    ('int main() { break; return 0; }', 'Semantic'),                       # break outside loop
    ('int main() { int a[3]; a[5] = 1; return 0; }', 'Semantic'),          # constant index out of bounds
    ('struct P { int x; } int main() { P p; p.z = 1; return 0; }', 'Semantic'),  # no such field
    ('struct P { int x; void m() { } } int main() { return 0; }', 'Semantic'),   # struct with method
    ('int main() { int a[3]; int b[3]; a = b; return 0; }', 'Semantic'),   # assign whole array
    ('int helper() { return 1; }', 'Semantic'),                            # no main
    ('int main() { int x = this; return 0; }', 'Semantic'),                # this outside class
    ('int main() { int z = 0; print(10 / z); return 0; }', 'Runtime'),   # division by zero
    ('int f(int n) { return f(n + 1); } int main() { return f(0); }', 'Runtime'),  # stack overflow
]


def main():
    examples_dir = os.path.join(ROOT, 'examples')
    passed = failed = 0

    print('--- example programs (optimized vs. not optimized) ---')
    for name, expected in sorted(EXPECTED.items()):
        path = os.path.join(examples_dir, name)
        if not os.path.exists(path):
            continue
        source = open(path).read()
        opt = compile_source(source, optimize=True)
        noopt = compile_source(source, optimize=False)
        ok = (opt['error'] is None and noopt['error'] is None
              and opt['output'] == noopt['output']
              and (expected is None or opt['output'] == expected))
        if ok:
            passed += 1
            print('PASS  %-28s (%d vs %d machine steps without optimizer)'
                  % (name, opt['steps'], noopt['steps']))
        else:
            failed += 1
            print('FAIL  %s' % name)
            print('   error:', opt['error'] or noopt['error'])
            print('   optimized output:\n' + opt['output'])
            if opt['output'] != noopt['output']:
                print('   NOT optimized output:\n' + noopt['output'])

    print('\n--- error detection ---')
    for source, phase in ERROR_CASES:
        r = compile_source(source)
        if r['error_phase'] == phase:
            passed += 1
            print('PASS  %-9s %s' % (phase, r['error']))
        else:
            failed += 1
            print('FAIL  expected %s error for: %s\n      got: %s' % (phase, source, r['error']))

    print('\n%d passed, %d failed' % (passed, failed))
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
