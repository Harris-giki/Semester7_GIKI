CS424L Compiler Construction Lab - Lab 8 (Syntax Trees and Intermediate Code Generation)
Muhammad Haris | BSCS-2023 | Reg no: 2023428

Report/          Lab 8 report (Word + PDF) in the submission format
Code/example/    handout example: example.y (from the manual), example.l, ast.h, ast.cpp
Code/            Exercise 1: task1_expr.y / task1_expr.l  (- / and brackets)
                 Exercise 2: task2_loops.y / task2_loops.l (while and do-while)
                 ast.h / ast.cpp: tree classes for both exercises (+ while_stmt, do_stmt)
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
    bison -d task1_expr.y
    flex task1_expr.l
    g++ -x c++ task1_expr.tab.c lex.yy.c ast.cpp -o task1
    ./task1 tests/task1.txt

Build and run exercise 2:
    cd Code
    bison -d task2_loops.y
    flex task2_loops.l
    g++ -x c++ task2_loops.tab.c lex.yy.c ast.cpp -o task2
    ./task2 tests/loops.txt
    ./task2 tests/loops_expr.txt
    ./task2 tests/error.txt
