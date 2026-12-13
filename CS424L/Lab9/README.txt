CS424L Compiler Construction Lab - Lab 9 (Intermediate Code for Expressions)
Muhammad Haris | BSCS-2023 | Reg no: 2023428

Report/          Lab 9 report (Word + PDF) in the submission format
Code/example/    handout example: translator.l and ast.h (typed in from the manual)
                 minus.txt shows that the handout parser groups - to the right
Code/            Exercise 1: task1_muldiv.l (* and / with correct precedence,
                 all operators left associative), ast.h (same as the handout)
Code/tests/      test inputs for the exercise
Screenshots/     terminal output of every run

Build and run the handout example:
    cd Code/example
    flex -o lex.yy.cpp translator.l
    g++ -w lex.yy.cpp -o translator      (-w hides the handout's missing-return warnings)
    ./translator input.txt
    ./translator minus.txt

Build and run the exercise:
    cd Code
    flex -o lex.yy.cpp task1_muldiv.l
    g++ lex.yy.cpp -o task1
    ./task1 tests/task1.txt
    ./task1 tests/handout.txt
    ./task1 tests/error.txt
