CS424L Compiler Construction Lab - Lab 7 (Parsing Through Bison with Ambiguous Grammars)
Muhammad Haris | BSCS-2023 | Reg no: 2023428

../reports/       Lab 7 report (Word + PDF) in the submission format
Code/example1/   handout example 1: ambiguous grammar (example.y, example.l)
                 shift_demo.y/.l: my addition, shows what bison's default shift computes
Code/example2/   handout example 2: same grammar with %left precedence
Code/            exercise: task1_calc.y and task1_calc.l (+ - * / ^ on ints and floats)
Code/tests/      test inputs for the exercise
Screenshots/     terminal output of every run

Build and run the handout examples:
    cd Code/example1
    bison -d -v example.y          (-v writes example.output with the states)
    flex example.l
    g++ example.tab.c lex.yy.c -o example1
    ./example1 input.txt
    (example2: same commands with example2.y / example2.l)

Build and run the exercise:
    cd Code
    bison -d -v task1_calc.y
    flex task1_calc.l
    g++ -x c++ task1_calc.tab.c lex.yy.c -o task1
    ./task1 tests/basic.txt
    ./task1 tests/power.txt
    ./task1 tests/precedence.txt
    ./task1 tests/errors.txt
    ./task1                        (or type expressions, one per line)
