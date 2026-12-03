"""
NovaC compiler package.

Phases (one file each):
    lexer.py        -> Phase 1: Lexical analysis      (PLY lex)
    parser.py       -> Phase 2: Syntax analysis       (PLY yacc, builds the AST)
    semantic.py     -> Phase 3: Semantic analysis     (symbol table + type checking)
    ir_generator.py -> Phase 4: Intermediate code     (three-address code)
    optimizer.py    -> Phase 5: Code optimization     (on the three-address code)
    codegen.py      -> Phase 6: Machine code          (assembly for the NovaVM)
    vm.py           -> Assembler + NovaVM simulator   (runs the machine code)
    driver.py       -> Runs all the phases in order
"""
