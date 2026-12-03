# NovaC — A Mini Compiler from Lexical Analysis to Machine Code

| Item | Details |
|---|---|
| **Course** | CS424 Compiler Construction — Term Project + OEL |
| **Compiler name** | NovaC (source language: NovaC, target: NovaVM machine code) |
| **Implementation** | Python 3, using the PLY (Python Lex-Yacc) compiler construction tool |

---

## 1. Group Members

| # | Name | Roll number | Contribution |
|---|---|---|---|
| 1 | Raja Bilal Khurram | 2023591 | Lexer, parser, grammar design |
| 2 | Muhammad Haris | 2023428 | Semantic analyzer, intermediate code generator |
| 3 | Muhammad Bilal Shaikh | 2023802 | Optimizer, code generator, NovaVM, GUI |

## 2. Compiler Name and Overview

**NovaC** compiles programs written in NovaC, a C-like language we designed, into machine code for
**NovaVM**, a register machine we also designed. The compiler implements every phase:

```
source.nc → Lexer → Parser → Semantic Analyzer → TAC Generator → Optimizer
           (tokens)  (AST)    (symbol table)      (3-address code) (better TAC)

          → Code Generator → Assembler → NovaVM
            (assembly)       (bytes)     (program output)
```

**Language features:** `int`, `float`, `bool`, `void`; global and local variables; 1-D arrays
(including arrays of structs and arrays inside structs); `struct`s; `class`es with fields, methods and
`this`; functions with parameters, return values and recursion; `if`/`else`, `while`, `for`, `break`,
`continue`; arithmetic, relational and short-circuit logical operators; nested block scopes; implicit
`int → float` conversion; `print`; `//` and `/* */` comments.

**Project files:**

| File | Phase |
|---|---|
| `compiler/lexer.py` | 1. Lexical analyzer (PLY lex) |
| `compiler/parser.py`, `ast_nodes.py` | 2. Syntax analyzer (PLY yacc, LALR(1)) and AST |
| `compiler/semantic.py` | 3. Semantic analyzer (symbol table, type checking) |
| `compiler/ir_generator.py` | 4. Intermediate code generation (three-address code) |
| `compiler/optimizer.py` | 5. Code optimization |
| `compiler/codegen.py` | 6. Machine code generation (NovaVM assembly + peephole) |
| `compiler/vm.py` | assembler, machine-code encoder and NovaVM simulator |
| `novac.py`, `gui.py` | command-line and graphical interfaces |
| `tests/run_tests.py` | automatic tests (30 test cases, all passing) |

### Grammar (summary)

```
program     → decl_list
decl        → var_decl | func_decl | struct_decl
var_decl    → type ID ; | type ID = expr ; | type ID [ INT_LIT ] ;
func_decl   → type ID ( params ) block
struct_decl → (struct | class) ID { member_list } opt_semi
statement   → var_decl | postfix = expr ; | if ( expr ) statement [else statement]
            | while ( expr ) statement | for ( for_init ; opt_expr ; for_update ) statement
            | return [expr] ; | break ; | continue ; | print ( print_args ) ;
            | expr ; | block
expr        → expr binop expr | - expr | ! expr | postfix
postfix     → primary | postfix [ expr ] | postfix . ID | postfix . ID ( args )
primary     → ID | ID ( args ) | INT_LIT | FLOAT_LIT | true | false | this | ( expr )
```
Operator precedence (low → high): `||`, `&&`, `== !=`, `< <= > >=`, `+ -`, `* / %`, unary `- !`.
The dangling-else ambiguity is resolved in favour of the nearest `if`. The LALR(1) table has
**no shift/reduce or reduce/reduce conflicts**.

---

## 3. Sample Examples and Outputs for the Lexer

**Input:**
```
int x = 10;
float y = 2.5; // a comment
if (x >= 5 && y != 0.0) print("ok");
```

**Output (token stream):**
```
LINE   COL   TOKEN        LEXEME
---------------------------------------------
1      1     INT          int
1      5     ID           x
1      7     ASSIGN       =
1      9     INT_LIT      10
1      11    SEMI         ;
2      1     FLOAT        float
2      7     ID           y
2      9     ASSIGN       =
2      11    FLOAT_LIT    2.5
2      14    SEMI         ;
3      1     IF           if
3      4     LPAREN       (
3      5     ID           x
3      7     GE           >=
3      10    INT_LIT      5
3      12    AND          &&
3      15    ID           y
3      17    NE           !=
3      20    FLOAT_LIT    0.0
3      23    RPAREN       )
3      25    PRINT        print
3      30    LPAREN       (
3      31    STRING_LIT   "ok"
3      35    RPAREN       )
3      36    SEMI         ;
---------------------------------------------
Total tokens: 25
```

The comment is removed, `>=`, `&&`, `!=` are recognised as single tokens (longest match), keywords
(`int`, `float`, `if`, `print`) are separated from identifiers, and every token carries its line and column.

**Lexical errors detected:** illegal characters (`@`, `#`), identifiers starting with a digit (`2abc`),
unterminated strings and unterminated block comments (see Section 9).

---

## 4. Sample Examples and Outputs for the Parser

The following program is used in Sections 4–7 to show every phase:
```c
// Small program used in the report to show every phase of the compiler
struct Point {
    int x;
    int y;
}

int square(int n) {
    return n * n;
}

int main() {
    Point p;
    p.x = 3;
    p.y = 2 * 2;
    int arr[3];
    int sum = 0;
    for (int i = 0; i < 3; i = i + 1) {
        arr[i] = square(i + 1);
        sum = sum + arr[i];
    }
    if (sum > 10 && p.x < p.y) {
        print("sum = ", sum);
    } else {
        print("small");
    }
    return 0;
}
```

**Abstract Syntax Tree produced by the parser:**
```
Program
├── Struct Point
│   ├── VarDecl int x
│   └── VarDecl int y
├── Function int square(int n)
│   └── Block
│       └── Return
│           └── BinOp '*'
│               ├── Var n
│               └── Var n
└── Function int main()
    └── Block
        ├── VarDecl Point p
        ├── Assign =
        │   ├── Field .x
        │   │   └── Var p
        │   └── Int 3
        ├── Assign =
        │   ├── Field .y
        │   │   └── Var p
        │   └── BinOp '*'
        │       ├── Int 2
        │       └── Int 2
        ├── VarDecl int arr[3]
        ├── VarDecl int sum
        │   └── Int 0
        ├── For
        │   ├── VarDecl int i
        │   │   └── Int 0
        │   ├── BinOp '<'
        │   │   ├── Var i
        │   │   └── Int 3
        │   ├── Assign =
        │   │   ├── Var i
        │   │   └── BinOp '+'
        │   │       ├── Var i
        │   │       └── Int 1
        │   └── Block
        │       ├── Assign =
        │       │   ├── Index []
        │       │   │   ├── Var arr
        │       │   │   └── Var i
        │       │   └── Call square()
        │       │       └── BinOp '+'
        │       │           ├── Var i
        │       │           └── Int 1
        │       └── Assign =
        │           ├── Var sum
        │           └── BinOp '+'
        │               ├── Var sum
        │               └── Index []
        │                   ├── Var arr
        │                   └── Var i
        ├── If
        │   ├── BinOp '&&'
        │   │   ├── BinOp '>'
        │   │   │   ├── Var sum
        │   │   │   └── Int 10
        │   │   └── BinOp '<'
        │   │       ├── Field .x
        │   │       │   └── Var p
        │   │       └── Field .y
        │   │           └── Var p
        │   ├── Block
        │   │   └── Print
        │   │       ├── String "sum = "
        │   │       └── Var sum
        │   └── Block
        │       └── Print
        │           └── String "small"
        └── Return
            └── Int 0
```

**Semantic analysis (symbol table, scopes and memory layout):**
```
SYMBOL TABLE
SCOPE          NAME         KIND        TYPE       SIZE  IR NAME
------------------------------------------------------------------
global         square       function    int        -     square
square         n            param       int        1     n
global         main         function    int        -     main
main           p            local var   Point      2     p
main           arr          local var   int[3]     3     arr
main           sum          local var   int        1     sum
main           i            local var   int        1     i

STRUCTS / CLASSES (memory layout)
------------------------------------------------------------------
struct Point  (size = 2 words)
    offset 0   int x
    offset 1   int y

Semantic analysis passed: no errors.
```

Symbol table and layout for the class example (`examples/03_structs_classes.nc`):
```
(memory layout)
------------------------------------------------------------------
struct Point  (size = 2 words)
    offset 0   int x
    offset 1   int y
class BankAccount  (size = 2 words)
    offset 0   int id
    offset 1   float balance
    method     void deposit()  -> compiled as BankAccount_deposit(this, ...)
    method     bool withdraw()  -> compiled as BankAccount_withdraw(this, ...)
    method     float getBalance()  -> compiled as BankAccount_getBalance(this, ...)
class Counter  (size = 6 words)
    offset 0   int count
    offset 1   int history[5]
    method     void reset()  -> compiled as Counter_reset(this, ...)
    method     void inc()  -> compiled as Counter_inc(this, ...)
```

---

## 5. Sample Examples of Intermediate Code Generation

Three-address code (quadruples) generated for the sample program. Arrays and struct fields are
accessed through address arithmetic (`&`, `+ offset`, `*`); the `&&` is translated with
short-circuit jumps; the `for` loop uses labels `L1` (test), `L2` (continue point), `L3` (exit).
```
function _start():
      t1 = call main, 0
      halt
end _start

function square(n):
      t2 = n * n
      return t2
end square

function main():
      t3 = &p
      t4 = t3 + 0
      *t4 = 3
      t5 = &p
      t6 = t5 + 1
      t7 = 2 * 2
      *t6 = t7
      sum = 0
      i = 0
  L1:
      t8 = i < 3
      ifFalse t8 goto L3
      t9 = &arr
      t10 = t9 + i
      t11 = i + 1
      param t11
      t12 = call square, 1
      *t10 = t12
      t13 = &arr
      t14 = t13 + i
      t15 = *t14
      t16 = sum + t15
      sum = t16
  L2:
      t17 = i + 1
      i = t17
      goto L1
  L3:
      t19 = sum > 10
      t18 = t19
      ifFalse t18 goto L5
      t20 = &p
      t21 = t20 + 0
      t22 = *t21
      t23 = &p
      t24 = t23 + 1
      t25 = *t24
      t26 = t22 < t25
      t18 = t26
  L5:
      ifFalse t18 goto L4
      print "sum = "
      print sum
      print_newline
      goto L6
  L4:
      print "small"
      print_newline
  L6:
      return 0
end main
```

---

## 6. Sample Examples of Code Optimization

### 6.1 The sample program

Optimized TAC:
```
function _start():
      call main, 0
      halt
end _start

function square(n):
      t2 = n * n
      return t2
end square

function main():
      t3 = &p
      *t3 = 3
      t5 = &p
      t6 = t5 + 1
      *t6 = 4
      sum = 0
      i = 0
  L1:
      t8 = i < 3
      ifFalse t8 goto L3
      t9 = &arr
      t10 = t9 + i
      t11 = i + 1
      param t11
      t12 = call square, 1
      *t10 = t12
      t13 = &arr
      t14 = t13 + i
      t15 = *t14
      sum = sum + t15
      i = i + 1
      goto L1
  L3:
      t19 = sum > 10
      t18 = t19
      ifFalse t19 goto L5
      t20 = &p
      t22 = *t20
      t23 = &p
      t24 = t23 + 1
      t25 = *t24
      t18 = t22 < t25
  L5:
      ifFalse t18 goto L4
      print "sum = "
      print sum
      print_newline
      goto L6
  L4:
      print "small"
      print_newline
  L6:
      return 0
end main
```

```
OPTIMIZATION REPORT
----------------------------------------
algebraic simplification       2
constant folding               1
constant/copy propagation      4
copy coalescing                3
dead code elimination          4
----------------------------------------
TAC instructions before: 48
TAC instructions after : 42
Removed: 6 instructions (12.5%)

PEEPHOLE (machine code level)
----------------------------------------
redundant loads removed        13
assembly instructions before : 117
assembly instructions after  : 105
```

Visible changes: `t4 = t3 + 0` was removed (algebraic simplification), `2 * 2` became `4`
(constant folding), `t16 = sum + t15; sum = t16` became `sum = sum + t15` (copy coalescing), and the
unused `continue` label and copies were removed (dead code elimination).

### 6.2 Optimization demo (`examples/04_optimization_demo.nc`)
```c
// Example 4: shows what the optimizer does
// Compare PHASE 4 (TAC) with PHASE 5 (optimized TAC)

// Here n is unknown at compile time, so the optimizer cannot compute
// everything - you can see each optimization separately.
int compute(int n) {
    int b = n;                 // copy propagation: b is replaced by n
    int c = b * 1 + 0;         // algebraic simplification: c = n
    int d = c * 2;             // strength reduction: c * 2 -> c + c
    int e = (4 + 6) * d;       // constant folding: (4 + 6) -> 10
    int unused = d * 100;      // dead code elimination: never used
    return e;
}

int main() {
    int a = 10 * 4 + 2;        // constant folding: 42
    int b = a;                 // copy propagation
    int unused = a * 100;      // dead code: never used
    bool debug = false;
    if (debug) {               // constant condition: whole block removed
        print("this is never printed");
    }
    while (false) {            // loop removed
        print("never");
    }
    int x = 5;
    int y = x + 3 - 1;         // constant propagation + folding: 7
    print("a = ", a, ", b = ", b, ", y = ", y);
    print("compute(3) = ", compute(3));
    return 0;
}
```

**Before optimization:**
```
function _start():
      t1 = call main, 0
      halt
end _start

function compute(n):
      b = n
      t2 = b * 1
      t3 = t2 + 0
      c = t3
      t4 = c * 2
      d = t4
      t5 = 4 + 6
      t6 = t5 * d
      e = t6
      t7 = d * 100
      unused = t7
      return e
end compute

function main():
      t8 = 10 * 4
      t9 = t8 + 2
      a = t9
      b = a
      t10 = a * 100
      unused = t10
      debug = false
      ifFalse debug goto L1
      print "this is never printed"
      print_newline
  L1:
  L2:
      ifFalse false goto L3
      print "never"
      print_newline
      goto L2
  L3:
      x = 5
      t11 = x + 3
      t12 = t11 - 1
      y = t12
      print "a = "
      print a
      print ", b = "
      print b
      print ", y = "
      print y
      print_newline
      print "compute(3) = "
      param 3
      t13 = call compute, 1
      print t13
      print_newline
      return 0
end main
```

**After optimization:**
```
function _start():
      call main, 0
      halt
end _start

function compute(n):
      t4 = n + n
      t6 = 10 * t4
      return t6
end compute

function main():
      print "a = "
      print 42
      print ", b = "
      print 42
      print ", y = "
      print 7
      print_newline
      print "compute(3) = "
      param 3
      t13 = call compute, 1
      print t13
      print_newline
      return 0
end main
```

```
OPTIMIZATION REPORT
----------------------------------------
algebraic simplification       2
constant condition             2
constant folding               6
constant/copy propagation      20
copy coalescing                1
dead code elimination          20
strength reduction             1
unreachable code removed       5
useless jump removed           2
----------------------------------------
TAC instructions before: 45
TAC instructions after : 18
Removed: 27 instructions (60.0%)

PEEPHOLE (machine code level)
----------------------------------------
redundant loads removed        2
assembly instructions before : 45
assembly instructions after  : 45
```

**Correctness:** the automatic tests compile every example program with and without optimization;
the outputs are identical in all cases.

---

## 7. Sample Examples of Machine Code Generation

### 7.1 Target machine (NovaVM)
* Registers `R0–R7` (`R0` = return value), `SP` (stack pointer), `FP` (frame pointer).
* Memory of 65 536 words: globals from address 0, then the stack.
* Addressing modes: immediate, direct `[100]`, base+offset `[FP±k]`, register indirect `[R1]`.
* Calling convention: arguments pushed by the caller; prologue `PUSH FP; MOV FP, SP; ADDI SP, SP, n`;
  return value in `R0`; epilogue `MOV SP, FP; POP FP; RET`.

Stack frame layout:
```
[FP+k] ... [FP+0]   locals and temporaries
[FP-1]              saved FP
[FP-2]              return address
[FP-3] ... [FP-2-n] arguments (last ... first)
```

### 7.2 Generated assembly
`_start` and `square`:
```
_start:
    PUSH   FP                     ; prologue: save old frame pointer
    MOV    FP, SP                 ; new frame starts here
    CALL   main
    HALT   

square:
    PUSH   FP                     ; prologue: save old frame pointer
    MOV    FP, SP                 ; new frame starts here
    ADDI   SP, SP, 1              ; reserve 1 word(s) for locals/temps
    LOAD   R1, [FP-3]             ; n
    LOAD   R2, [FP-3]             ; n
    MUL    R1, R1, R2             ; t2 = n * n
    STORE  R1, [FP+0]             ; t2
    MOV    R0, R1                 ; t2
    MOV    SP, FP                 ; epilogue: free the frame
    POP    FP
    RET
```

`main` (beginning):
```
main:
    PUSH   FP                     ; prologue: save old frame pointer
    MOV    FP, SP                 ; new frame starts here
    ADDI   SP, SP, 25             ; reserve 25 word(s) for locals/temps
    LEA    R1, [FP+0]             ; t3 = &p
    STORE  R1, [FP+7]             ; t3
    LI     R2, 3
    STORE  R2, [R1]               ; *t3 = 3
    LEA    R1, [FP+0]             ; t5 = &p
    STORE  R1, [FP+8]             ; t5
    LI     R2, 1
    ADD    R1, R1, R2             ; t6 = t5 + 1
    STORE  R1, [FP+9]             ; t6
    LI     R2, 4
    STORE  R2, [R1]               ; *t6 = 4
    LI     R1, 0
    STORE  R1, [FP+5]             ; sum
    LI     R1, 0
    STORE  R1, [FP+6]             ; i
L1:
    LOAD   R1, [FP+6]             ; i
    LI     R2, 3
    SLT    R1, R1, R2             ; t8 = i < 3
    STORE  R1, [FP+10]            ; t8
    JZ     R1, L3                 ; ifFalse t8 goto L3
    LEA    R1, [FP+2]             ; t9 = &arr
    STORE  R1, [FP+11]            ; t9
    LOAD   R2, [FP+6]             ; i
    ADD    R1, R1, R2             ; t10 = t9 + i
    STORE  R1, [FP+12]            ; t10
    LOAD   R1, [FP+6]             ; i
    LI     R2, 1
    ADD    R1, R1, R2             ; t11 = i + 1
    STORE  R1, [FP+13]            ; t11
    PUSH   R1                     ; argument
    CALL   square
    ADDI   SP, SP, -1             ; remove 1 argument(s)
    STORE  R0, [FP+14]            ; t12
    LOAD   R1, [FP+12]            ; t10
    LOAD   R2, [FP+14]            ; t12
    STORE  R2, [R1]               ; *t10 = t12
    LEA    R1, [FP+2]             ; t13 = &arr
    STORE  R1, [FP+15]            ; t13
    LOAD   R2, [FP+6]             ; i
    ADD    R1, R1, R2             ; t14 = t13 + i
    STORE  R1, [FP+16]            ; t14
    LOAD   R2, [R1]               ; t15 = *t14
    STORE  R2, [FP+17]            ; t15
    LOAD   R1, [FP+5]             ; sum
    LOAD   R2, [FP+17]            ; t15
    ADD    R1, R1, R2             ; sum = sum + t15
    STORE  R1, [FP+5]             ; sum
    LOAD   R1, [FP+6]             ; i
    LI     R2, 1
    ADD    R1, R1, R2             ; i = i + 1
    STORE  R1, [FP+6]             ; i
    JMP    L1
L3:
    LOAD   R1, [FP+5]             ; sum
    LI     R2, 10
    ... (36 more lines)
```

### 7.3 Machine code (assembled bytes)
Every instruction is encoded as an opcode byte followed by its operands (register numbers,
addressing-mode byte `A0`/`B0`/`C0` + offset/address, 4-byte integers, 8-byte floats).
```
ADDR  MACHINE CODE (hex)                 ASSEMBLY
------------------------------------------------------------------------------
      <_start>
0000  40 09                                PUSH   FP
0001  05 09 08                             MOV    FP, SP
0002  33 00 0F                             CALL   main
0003  00                                   HALT
      <square>
0004  40 09                                PUSH   FP
0005  05 09 08                             MOV    FP, SP
0006  15 08 08 00 00 00 01                 ADDI   SP, SP, 1
0007  02 01 B0 FF FD                       LOAD   R1, [FP-3]
0008  02 02 B0 FF FD                       LOAD   R2, [FP-3]
0009  12 01 01 02                          MUL    R1, R1, R2
0010  03 01 B0 00 00                       STORE  R1, [FP+0]
0011  05 00 01                             MOV    R0, R1
0012  05 08 09                             MOV    SP, FP
0013  41 09                                POP    FP
0014  34                                   RET
      <main>
0015  40 09                                PUSH   FP
0016  05 09 08                             MOV    FP, SP
0017  15 08 08 00 00 00 19                 ADDI   SP, SP, 25
0018  04 01 B0 00 00                       LEA    R1, [FP+0]
...
105 instructions, 466 bytes of machine code
```

### 7.4 Execution on the NovaVM
Output of the sample program:
```
sum = 14
```

Output of the struct/class example (`examples/03_structs_classes.nc`):
```
p = (3, 4)
squared distance from origin = 25
path[0] = (0, 0)
path[1] = (1, 1)
path[2] = (2, 4)
withdraw 1000 ok? false
withdraw 100 ok? true
account 1001 balance = 650.5
counter = 7, history[3] = 30
```

---

## 8. Interface of our Compiler

NovaC has two interfaces:

**1. Graphical interface (`python gui.py`)** — a code editor on the left and one tab per phase on
the right: *Tokens, Parse Tree, Semantic, TAC, Optimized, Assembly, Machine Code, Output*. The toolbar
has *Open*, *Save*, *Compile & Run (F5)*, an *Optimize* on/off switch and a list of example programs.
Errors appear in red in the status bar and the line with the error is highlighted in the editor.

> _[Insert screenshot of the GUI showing a successful compilation here]_
>
> _[Insert screenshot of the GUI showing an error with the highlighted line here]_

**2. Command-line interface (`python novac.py file.nc [options]`)** — prints all phases, or only
the ones selected with `--tokens --ast --symbols --ir --opt --asm --machine --run`; `--no-opt` disables
optimization; `-o file.asm` saves the assembly.

---

## 9. Error Handling

**Lexical error**

```c
int main() {
    int y = x @ 2;
    return 0;
}
```

Compiler output: `Lexical Error (line 2): illegal character '@'`

**Syntax error**

```c
int main() {
    int x = 5
    print(x);
    return 0;
}
```

Compiler output: `Syntax Error (line 3): unexpected token 'print' (PRINT)`

**Semantic error (type)**

```c
int main() {
    int x = 5;
    bool flag = true;
    int y = x + flag;
    return 0;
}
```

Compiler output: `Semantic Error (line 4): operator '+' needs numbers, got 'int' and 'bool'`

**Semantic error (undeclared)**

```c
int main() {
    count = 3;
    return 0;
}
```

Compiler output: `Semantic Error (line 2): undeclared variable 'count'`

**Runtime error**

```c
int main() {
    int z = 0;
    print(10 / z);
    return 0;
}
```

Compiler output: `Runtime Error: division by zero`

Other errors detected: duplicate declarations, wrong number/type of arguments, wrong return type,
missing return, `break`/`continue` outside a loop, constant array index out of bounds, unknown
field/method, methods in a `struct`, assigning a whole array/struct, `this` outside a class, missing
`main`, stack overflow.

---

## 10. Testing

`python tests/run_tests.py` runs 30 automatic tests: 6 example programs (each compiled with and without
the optimizer and compared with the expected output) and 24 incorrect programs (each must be rejected by
the correct phase). **Result: 30 passed, 0 failed.**

## 11. Limitations and Future Work

Only 1-D arrays; no string variables or input; arrays/structs cannot be passed to functions by value;
no inheritance; no runtime bounds checking; simple memory-based register usage; optimizations are local
to basic blocks. Future work: register allocation by graph colouring, global data-flow optimizations
(common subexpressions, loop-invariant code motion), runtime bounds checks, and an x86-64 back end.

## 12. Conclusion

NovaC implements a complete compilation pipeline — lexical, syntax and semantic analysis, three-address
intermediate code, machine-independent optimization, and machine code generation for a register machine
that we also simulate. It compiles moderately complex programs using functions, recursion, loops, arrays,
structs and classes, and the effect of every phase can be inspected through the GUI or the command line.
