CS424L Compiler Construction Lab - Lab 11 (Type Checking and Type Coercion)
Muhammad Haris | BSCS-2026 | Reg no: 2023428

Report/          Lab 11 report (Word + PDF) in the submission format
Code/example/    handout example (int and float): example.y, example.l, ast.h, ast.cpp
                 (the manual only gives the input and output, so this code is mine)
Code/            Exercise 1: task1_bool.y / task1_bool.l with ast.h / ast.cpp
                 (type bool, true/false, if(a) with coercion to bool)
Code/tests/      test inputs
Screenshots/     terminal output of every run

Build and run the handout example:
    cd Code/example
    bison -d example.y
    flex example.l
    g++ -x c++ example.tab.c lex.yy.c ast.cpp -o example
    ./example input.txt
    ./example ../tests/types.txt
    ./example ../tests/type_errors.txt

Build and run the exercise:
    cd Code
    bison -d task1_bool.y
    flex task1_bool.l
    g++ -x c++ task1_bool.tab.c lex.yy.c ast.cpp -o task1
    ./task1 tests/bool.txt
    ./task1 tests/bool_errors.txt
