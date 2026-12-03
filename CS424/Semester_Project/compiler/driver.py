"""
driver.py - Runs all the phases of the compiler one after another.

    source code
        |  Phase 1  lexer.py         -> tokens
        |  Phase 2  parser.py        -> abstract syntax tree (AST)
        |  Phase 3  semantic.py      -> symbol table + type-checked AST
        |  Phase 4  ir_generator.py  -> three-address code (TAC)
        |  Phase 5  optimizer.py     -> optimized TAC
        |  Phase 6  codegen.py       -> NovaVM assembly
        |           vm.py            -> machine code bytes + execution
        v
    program output

The result of every phase is saved in a dictionary so the command-line
tool (novac.py) and the GUI (gui.py) can show it.
"""

import copy
from .errors import CompileError
from .lexer import tokenize, tokens_to_text
from .parser import parse
from .ast_nodes import tree_to_string
from .semantic import SemanticAnalyzer
from .ir_generator import IRGenerator
from .optimizer import Optimizer
from .codegen import CodeGenerator
from .vm import assemble, machine_code_listing, NovaVM

PHASES = ['tokens', 'ast', 'symbols', 'ir', 'optimized', 'asm', 'machine', 'output']


def compile_source(source, optimize=True, run=True):
    result = dict((p, '') for p in PHASES)
    result['error'] = None
    result['error_phase'] = None
    result['opt_report'] = ''
    vm = None
    try:
        # Phase 1: lexical analysis
        result['tokens'] = tokens_to_text(tokenize(source))

        # Phase 2: syntax analysis
        tree = parse(source)
        result['ast'] = tree_to_string(tree)

        # Phase 3: semantic analysis
        analyzer = SemanticAnalyzer()
        analyzer.analyze(tree)
        result['symbols'] = analyzer.table_to_text()

        # Phase 4: intermediate code (three-address code)
        ir = IRGenerator(analyzer).generate(tree)
        result['ir'] = ir.to_text()

        # Phase 5: optimization
        if optimize:
            ir = copy.deepcopy(ir)
            ir, report = Optimizer(ir.globals.keys()).optimize(ir)
            result['optimized'] = ir.to_text()
            result['opt_report'] = report
        else:
            result['optimized'] = '(optimization disabled)\n\n' + ir.to_text()

        # Phase 6: machine code generation
        gen = CodeGenerator()
        asm, before, after = gen.generate(ir)
        result['asm'] = asm
        result['opt_report'] += ('\n\nPEEPHOLE (machine code level)\n' + '-' * 40 +
                                 '\nredundant loads removed        %d' % gen.peephole_count +
                                 '\nassembly instructions before : %d' % before +
                                 '\nassembly instructions after  : %d' % after)

        program, labels, globals_size = assemble(asm)
        result['machine'] = machine_code_listing(program, labels)

        # Run the machine code on the NovaVM
        if run:
            vm = NovaVM(program, labels, globals_size)
            output = vm.run()
            result['output'] = output
            result['steps'] = vm.steps
            result['exit_code'] = vm.reg['R0']

    except CompileError as e:
        result['error'] = str(e)
        result['error_phase'] = e.phase
        if vm is not None:                       # runtime error: keep the output printed so far
            partial = list(vm.output) + ([vm.current_line] if vm.current_line else [])
            result['output'] = '\n'.join(partial)
    return result
