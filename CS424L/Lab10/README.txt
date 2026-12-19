CS424L Compiler Construction Lab - Lab 10 (Translating Logical and Relational Expressions)
Muhammad Haris | BSCS-2023 | Reg no: 2023428

Report/          Lab 10 report (Word + PDF) in the submission format
Code/example/    handout example: example.y (from the manual), example.l, ast.h, ast.cpp
Code/            Exercise 1: task1_logic.y / task1_logic.l   (&& || ! and brackets)
                 Exercise 2: task2_ifelse.y / task2_ifelse.l (if/else, blocks, nesting)
                 ast.h / ast.cpp: tree classes for both exercises
Code/tests/      test inputs for the exercises
Screenshots/     terminal output of every run

Build and run the handout example:
    cd Code/example
    bison -d example.y
    flex example.l
    g++ -x c++ example.tab.c lex.yy.c ast.cpp -o example
    ./example input.txt

Build and run exercise 1:
    cd Code
    bison -d task1_logic.y
    flex task1_logic.l
    g++ -x c++ task1_logic.tab.c lex.yy.c ast.cpp -o task1
    ./task1 tests/logic.txt

Build and run exercise 2:
    cd Code
    bison -d task2_ifelse.y
    flex task2_ifelse.l
    g++ -x c++ task2_ifelse.tab.c lex.yy.c ast.cpp -o task2
    ./task2 tests/ifelse.txt
    ./task2 tests/nested.txt
    ./task2 tests/dangling.txt
    ./task2 tests/error.txt
