"""
novac.py - Command-line interface of the NovaC compiler.

Usage:
    python novac.py examples/01_factorial.nc            (show every phase)
    python novac.py examples/01_factorial.nc --run      (only the program output)
    python novac.py examples/01_factorial.nc --tokens --ir
    python novac.py examples/01_factorial.nc -o out.asm (save the assembly)

Options to show only some phases:
    --tokens  --ast  --symbols  --ir  --opt  --asm  --machine  --run
Other options:
    --no-opt      turn the optimizer off
    -o FILE       write the generated assembly to FILE
"""

import argparse
import sys
from compiler.driver import compile_source

SECTIONS = [
    ('tokens', 'PHASE 1: LEXICAL ANALYSIS (tokens)', 'tokens'),
    ('ast', 'PHASE 2: SYNTAX ANALYSIS (abstract syntax tree)', 'ast'),
    ('symbols', 'PHASE 3: SEMANTIC ANALYSIS (symbol table + type checking)', 'symbols'),
    ('ir', 'PHASE 4: INTERMEDIATE CODE (three-address code)', 'ir'),
    ('opt', 'PHASE 5: CODE OPTIMIZATION (optimized three-address code)', 'optimized'),
    ('asm', 'PHASE 6: MACHINE CODE GENERATION (NovaVM assembly)', 'asm'),
    ('machine', 'MACHINE CODE (assembled bytes)', 'machine'),
    ('run', 'PROGRAM OUTPUT (running on the NovaVM)', 'output'),
]


def banner(title):
    print('=' * 78)
    print(' ' + title)
    print('=' * 78)


def main():
    ap = argparse.ArgumentParser(description='NovaC compiler: compiles a .nc file and runs it on the NovaVM')
    ap.add_argument('file', help='NovaC source file (.nc)')
    for key, title, _ in SECTIONS:
        ap.add_argument('--' + key, action='store_true', help='show: ' + title.lower())
    ap.add_argument('--no-opt', action='store_true', help='disable the optimizer')
    ap.add_argument('-o', '--output', help='write the assembly to this file')
    args = ap.parse_args()

    with open(args.file) as f:
        source = f.read()

    result = compile_source(source, optimize=not args.no_opt)

    chosen = [s for s in SECTIONS if getattr(args, s[0])]
    if not chosen:
        chosen = SECTIONS                      # nothing chosen -> show everything

    for key, title, field in chosen:
        if result[field] == '' and result['error'] and key != 'run':
            continue
        banner(title)
        print(result[field])
        if key == 'opt' and result['opt_report']:
            print()
            print(result['opt_report'])
        print()

    if args.output and result['asm']:
        with open(args.output, 'w') as f:
            f.write(result['asm'] + '\n')
        print('Assembly written to', args.output)

    if result['error']:
        print('*** COMPILATION FAILED ***' if result['error_phase'] != 'Runtime' else '*** RUNTIME ERROR ***')
        print(result['error'])
        sys.exit(1)
    if 'run' in [c[0] for c in chosen]:
        print('[program finished: main returned %s, %d machine instructions executed]'
              % (result.get('exit_code'), result.get('steps', 0)))


if __name__ == '__main__':
    main()
