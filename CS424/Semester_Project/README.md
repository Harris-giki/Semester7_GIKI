# NovaC Compiler

**CS424 Compiler Construction – Term Project + OEL**

NovaC is a mini compiler for a small C-like language, written in Python.
It runs **every phase of a real compiler**, from reading the source file to
producing machine code, and then runs that machine code on a virtual machine
(the **NovaVM**).

```
 source.nc ──► Lexer ──► Parser ──► Semantic ──► Intermediate ──► Optimizer ──► Code      ──► Assembler ──► NovaVM
              (tokens)   (AST)      Analyzer     Code (TAC)       (TAC)         Generator     (bytes)       (runs it)
                                    (symbols)                                   (assembly)
```

| Group member | Roll number | Contribution |
|---|---|---|
| Raja Bilal Khurram | 2023591 | Lexer, parser, grammar design |
| Muhammad Haris | 2023428 | Semantic analyzer, intermediate code generator |
| Muhammad Bilal Shaikh | 2023802 | Optimizer, code generator, NovaVM, GUI |

---

## 1. Requirements

* **Python 3.8 or newer**
* **PLY** (Python Lex-Yacc) — the compiler-construction tool we used for the lexer and parser
* **Tkinter** — only for the GUI (the command-line version works without it)

## 2. Setup (one time)

Open a terminal **inside the `NovaC_Compiler` folder**.

### Windows
```bash
pip install -r requirements.txt
```
(Tkinter is already included with the normal Windows Python installer.)

### macOS
Create a virtual environment with Tkinter support (one time):
```bash
brew install python-tk@3.13
```
```bash
python3.13 -m venv .venv
```
```bash
.venv/bin/pip install -r requirements.txt
```

> On macOS, use `.venv/bin/python` wherever this README says `python`.
> The old Apple Python (`/usr/bin/python3`, Tk 8.5) cannot open the GUI on new macOS versions.

### Linux
```bash
sudo apt install python3-tk
```
```bash
pip install -r requirements.txt
```

## 3. How to run

### a) The GUI (best for the demo)
```bash
python gui.py
```
* Choose a program from the **Examples** list (or type your own / **Open...** a `.nc` file).
* Press **Compile & Run** (or **F5**).
* The tabs on the right show the result of every phase:
  `1. Tokens`, `2. Parse Tree`, `3. Semantic`, `4. TAC`, `5. Optimized`, `6. Assembly`, `Machine Code`, `Output`.
* Untick **Optimize** to see the program compiled without optimization.
* If there is an error, the status bar shows it in red and the wrong line is highlighted.

### b) The command line
Show every phase:
```bash
python novac.py examples/00_report_sample.nc
```
Only run the program:
```bash
python novac.py examples/03_structs_classes.nc --run
```
Show only some phases (any combination):
```bash
python novac.py examples/04_optimization_demo.nc --ir --opt
```
All options:

| Option | Shows |
|---|---|
| `--tokens` | Phase 1 – token table |
| `--ast` | Phase 2 – abstract syntax tree |
| `--symbols` | Phase 3 – symbol table + type check result |
| `--ir` | Phase 4 – three-address code |
| `--opt` | Phase 5 – optimized three-address code + optimization report |
| `--asm` | Phase 6 – NovaVM assembly |
| `--machine` | assembled machine code (hex bytes) |
| `--run` | program output |
| `--no-opt` | turn the optimizer off |
| `-o out.asm` | save the assembly to a file |

### c) Run the automatic tests
```bash
python tests/run_tests.py
```
This compiles every example **with and without** the optimizer (outputs must match the expected
output), and checks 24 wrong programs to make sure each error is found by the right phase.
Expected result: `30 passed, 0 failed`.

## 4. Example programs (`examples/`)

| File | Shows |
|---|---|
| `00_report_sample.nc` | small program used in the report (struct, array, function, loop, if, &&) |
| `01_factorial.nc` | functions, recursion, `while`, `for` |
| `02_arrays_sorting.nc` | global arrays, bubble sort, nested loops, int → float |
| `03_structs_classes.nc` | `struct`, `class` with methods and `this`, arrays of structs |
| `04_optimization_demo.nc` | every optimization (compare `--ir` with `--opt`) |
| `05_primes_control.nc` | `break`, `continue`, `%`, short-circuit `&&` / `\|\|` |
| `06_students_matrix.nc` | bigger program: array of structs containing arrays, matrix multiply, nested scopes |
| `error_lexical.nc`, `error_syntax.nc`, `error_semantic.nc` | one error for each front-end phase |

## 5. The NovaC language (quick reference)

```c
struct Point { int x; int y; }              // struct: fields only

class Counter {                             // class: fields + methods
    int count;
    void inc() { this.count = this.count + 1; }
}

int total = 0;                              // global variable
int data[10];                               // global array

int square(int n) { return n * n; }         // function

int main() {                                // every program needs int main()
    int a = 5;  float f = 2.5;  bool ok = true;
    int arr[3];  arr[0] = square(a);
    Point p;  p.x = 1;
    Counter c;  c.inc();
    for (int i = 0; i < 3; i = i + 1) { if (i == 1) continue; }
    while (a > 0) { a = a - 1; if (a == 2) break; }
    if (ok && f > 1.0) { print("f = ", f); } else { print("no"); }
    return 0;
}
```

* Types: `int`, `float`, `bool`, `void`, struct/class names, 1-D arrays (also arrays of structs and arrays inside structs)
* Operators: `+ - * / %`, `< <= > >= == !=`, `&& || !` (short-circuit), unary `-`
* Statements: declarations, assignment, `if`/`else`, `while`, `for`, `break`, `continue`, `return`, `print(...)`, blocks `{ }`
* Comments: `// line` and `/* block */`
* `print(a, " text ", b)` prints all arguments and then a new line
* Inside a method, fields and other methods are used through `this` (`this.count`, `this.inc()`)

## 6. Project structure

```
NovaC_Compiler/
├── novac.py               command-line interface
├── gui.py                 graphical interface (Tkinter)
├── requirements.txt       ply
├── compiler/
│   ├── lexer.py           Phase 1  Lexical analyzer   (PLY lex)
│   ├── parser.py          Phase 2  Syntax analyzer    (PLY yacc, LALR(1)) -> AST
│   ├── ast_nodes.py       AST node classes + tree printer
│   ├── semantic.py        Phase 3  Semantic analyzer  (symbol table, type checking)
│   ├── ir_generator.py    Phase 4  Three-address code generator
│   ├── optimizer.py       Phase 5  Optimizer
│   ├── codegen.py         Phase 6  Machine code generator (NovaVM assembly)
│   ├── vm.py              Assembler + machine-code encoder + NovaVM simulator
│   ├── operations.py      arithmetic shared by optimizer and VM
│   ├── errors.py          CompileError
│   └── driver.py          runs all phases in order
├── examples/              sample .nc programs
├── tests/run_tests.py     automatic tests
└── docs/
    ├── CODE_EXPLANATION.md   detailed explanation of the whole compiler
    ├── VIVA_QUESTIONS.md     viva preparation questions with answers
    └── REPORT.md / REPORT.pdf  project report (with sample outputs of every phase)
```

## 7. Submission checklist

1. Check the contribution split in the group-members table (this README + `docs/REPORT.md`).
2. Take screenshots of the GUI for the "Interface" section of the report.
3. Zip the folder **without** the `.venv` folder (it is large and only works on this Mac).
4. Include `docs/REPORT.pdf` in the zip.
