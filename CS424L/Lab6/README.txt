CS424L Compiler Construction Lab - Lab 6 (Parsing Through Bison)
Muhammad Haris | BSCS-2023 | Reg no: 2023428

../reports/       Lab 6 report (Word + PDF) in the submission format
Code/example1/   handout example 1: parsing an expression (example.y, example.l)
Code/example2/   handout example 2: evaluating an expression (int)
Code/example3/   handout example 3: evaluating with double values
Code/            exercise: task1_calc.y and task1_calc.l (adds - * / and brackets)
Code/tests/      test inputs for the exercise
Screenshots/     terminal output of every run

Build and run the handout examples (same commands in each folder):
    cd Code/example1
    bison -d example.y
    flex example.l
    g++ example.tab.c lex.yy.c -o example1
    ./example1 input.txt

Build and run the exercise:
    cd Code
    bison -d task1_calc.y
    flex task1_calc.l
    g++ -x c++ task1_calc.tab.c lex.yy.c -o task1
    ./task1 tests/basic.txt
    ./task1 tests/precedence.txt
    ./task1 tests/errors.txt
    ./task1                      (or type expressions, each ending with ;)
