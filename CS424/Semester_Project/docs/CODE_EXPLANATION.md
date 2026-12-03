# NovaC Compiler — Complete Code Explanation

This document explains **how the compiler works and why we built it this way**, phase by phase
and file by file. Read it together with the code: every file also has a comment block at the
top that explains it.

---

## 0. The big picture

A compiler translates a program from one language (here: **NovaC**, a small C-like language) into
another (here: **machine code for the NovaVM**). We split the work into phases. Each phase takes the
output of the previous phase as input:

| # | Phase | File | Input | Output |
|---|---|---|---|---|
| 1 | Lexical analysis | `compiler/lexer.py` | source text | list of tokens |
| 2 | Syntax analysis | `compiler/parser.py`, `ast_nodes.py` | tokens | Abstract Syntax Tree (AST) |
| 3 | Semantic analysis | `compiler/semantic.py` | AST | checked + annotated AST, symbol table |
| 4 | Intermediate code generation | `compiler/ir_generator.py` | annotated AST | Three-Address Code (TAC) |
| 5 | Code optimization | `compiler/optimizer.py` | TAC | smaller, faster TAC |
| 6 | Machine code generation | `compiler/codegen.py` | TAC | NovaVM assembly |
| – | Assembler + Virtual Machine | `compiler/vm.py` | assembly | machine code bytes + program output |

`compiler/driver.py` calls the phases in this order and stores each result so the CLI (`novac.py`)
and the GUI (`gui.py`) can show them.

**Phases 1–3 are the front end** (they understand the source language and find errors).
**Phases 4–6 are the back end** (they produce code). The TAC in the middle is what makes the front end
and back end independent: to target a real CPU we would only rewrite `codegen.py`.

### Which "compiler construction tools" did we use?
**PLY (Python Lex-Yacc)**. It is the Python version of the classic Unix tools **Lex** (lexer generator)
and **Yacc** (parser generator). We write regular expressions for tokens and BNF grammar rules;
PLY generates the scanner and an **LALR(1)** parsing table for us, exactly like Lex/Yacc do for C.

---

## 1. Phase 1 — Lexical Analyzer (`lexer.py`)

**Job:** read characters, group them into **tokens**, skip spaces and comments, report illegal characters.

### How it is written with PLY lex
* `tokens = [...]` – the list of all token names.
* `reserved = {'int': 'INT', 'while': 'WHILE', ...}` – keywords.
* **String rules** like `t_PLUS = r'\+'` define simple tokens with a regular expression.
* **Function rules** like `def t_INT_LIT(t): r'\d+'` are used when the token needs code
  (here: converting `"42"` to the integer `42`). The regex is the function's docstring.
* PLY tries **function rules first, in the order written**, then string rules **sorted by longest
  regex first** – that is why `==` is matched before `=` and `<=` before `<` (the *longest match* rule).

### Token classes
| Class | Examples | Token names |
|---|---|---|
| Keywords | `int float bool void if else while for return break continue struct class this true false print` | `INT`, `IF`, ... |
| Identifiers | `x`, `count`, `Point` | `ID` |
| Literals | `42`, `3.14`, `"hello"` | `INT_LIT`, `FLOAT_LIT`, `STRING_LIT` |
| Operators | `+ - * / % == != < <= > >= && \|\| ! =` | `PLUS`, `EQ`, `AND`, ... |
| Punctuation | `( ) { } [ ] ; , .` | `LPAREN`, `SEMI`, `DOT`, ... |

### Important details
* **Keywords vs identifiers:** `t_ID` matches any word, then looks it up in `reserved`.
  So `while` becomes `WHILE` but `whilex` stays an `ID`.
* **FLOAT before INT:** `t_FLOAT_LIT` (`\d+\.\d+`) is written before `t_INT_LIT` so `3.14` is one
  float, not `3`, `.`, `14`.
* **Line numbers:** `t_newline` counts newlines (`t.lexer.lineno`). Block comments also add their
  newlines. Every token carries its line so all later errors can say *"line 7"*.
* **Comments** (`//...` and `/* ... */`) match a rule that returns nothing → the token is thrown away.
* **Lexical errors** (raise `CompileError('Lexical', ...)`):
  * illegal character, e.g. `@` or `#` (`t_error`)
  * identifier starting with a digit, e.g. `2abc` (`t_BAD_IDENTIFIER`)
  * unterminated string `"hello` and unterminated comment `/* ...`
* **Escape sequences** in strings (`\n`, `\t`, `\"`, `\\`) are converted in `t_STRING_LIT`.

Output: a table `LINE COL TOKEN LEXEME` (`tokens_to_text`).

---

## 2. Phase 2 — Syntax Analyzer (`parser.py`, `ast_nodes.py`)

**Job:** check that the tokens follow the **grammar**, and build the **Abstract Syntax Tree**.

### Parsing method
PLY yacc builds an **LALR(1)** table — a **bottom-up, shift-reduce** parser:
* **shift** = push the next token on the stack,
* **reduce** = when the top of the stack matches the right side of a rule, replace it by the left side
  and run the rule's Python function (which builds an AST node).
* The `(1)` means it looks **one token ahead** to decide.

Each grammar rule is a Python function whose **docstring is the rule**:
```python
def p_while_stmt(p):
    'while_stmt : WHILE LPAREN expr RPAREN statement'
    p[0] = ast.While(p[3], p[5], p.lineno(1))
```
`p[1]...p[n]` are the values of the right-hand symbols; we store the new node in `p[0]`.

### The grammar of NovaC (BNF)
```
program      → decl_list
decl_list    → decl_list decl | decl
decl         → var_decl | func_decl | struct_decl
type         → int | float | bool | void | ID
var_decl     → type ID ;
             | type ID = expr ;
             | type ID [ INT_LIT ] ;
func_decl    → type ID ( params ) block
params       → param_list | ε
param_list   → param_list , param | param
param        → type ID
struct_decl  → struct ID { member_list } opt_semi
             | class  ID { member_list } opt_semi
member_list  → member_list var_decl | member_list func_decl | ε

block        → { stmt_list }
stmt_list    → stmt_list statement | ε
statement    → var_decl | assign_stmt | if_stmt | while_stmt | for_stmt | return_stmt
             | break_stmt | continue_stmt | print_stmt | expr_stmt | block
assign_stmt  → assignment ;
assignment   → postfix = expr
if_stmt      → if ( expr ) statement
             | if ( expr ) statement else statement
while_stmt   → while ( expr ) statement
for_stmt     → for ( for_init ; opt_expr ; for_update ) statement
for_init     → type ID = expr | assignment | ε
for_update   → assignment | ε
return_stmt  → return expr ; | return ;
break_stmt   → break ;
continue_stmt→ continue ;
print_stmt   → print ( print_args ) ;
print_arg    → STRING_LIT | expr
expr_stmt    → expr ;

expr         → expr (+ | - | * | / | % | < | <= | > | >= | == | != | && | ||) expr
             | - expr | ! expr | postfix
postfix      → primary
             | postfix [ expr ]                  (array element)
             | postfix . ID                      (field)
             | postfix . ID ( args )             (method call)
primary      → ID | ID ( args ) | INT_LIT | FLOAT_LIT | true | false | this | ( expr )
args         → arg_list | ε
arg_list     → arg_list , expr | expr
```

### How ambiguity is removed — the `precedence` table
The rule `expr → expr + expr | expr * expr` is ambiguous (`1 + 2 * 3` has two trees). Instead of
writing many levels of rules (`expr/term/factor`) we give PLY a precedence table, lowest first:
```
||   <   &&   <   == !=   <   < <= > >=   <   + -   <   * / %   <   unary - !
```
All binary operators are **left-associative** (`a - b - c` = `(a - b) - c`); unary minus and `!` are
right-associative. `%prec UMINUS` tells PLY that `-x` binds tighter than `*`.

**Dangling else:** in `if (a) if (b) x = 1; else x = 2;` the `else` belongs to the **nearest** `if`.
We give the rule without `else` the low precedence `IFX`, so on seeing `else` the parser **shifts**
instead of reducing. Result: the grammar builds with **0 shift/reduce and 0 reduce/reduce conflicts**.

### Why `type → ID` causes no conflict
`Point p;` (declaration) and `p.x = 1;` (statement) both start with `ID`. After reading the first
`ID` the parser looks at the next token: if it is another `ID` it reduces to `type`, otherwise to an
expression. One token of lookahead is enough — that is exactly what LALR(1) gives us.

### The AST (`ast_nodes.py`)
The parse tree contains every grammar detail (parentheses, semicolons…). We build an **Abstract**
Syntax Tree that keeps only the meaning. Node classes:
* program level: `Program`, `StructDecl`, `FuncDecl`, `Param`, `VarDecl`
* statements: `Block`, `Assign`, `If`, `While`, `For`, `Return`, `Break`, `Continue`, `Print`, `ExprStmt`
* expressions: `IntLit`, `FloatLit`, `BoolLit`, `StringLit`, `Var`, `This`, `BinOp`, `UnaryOp`,
  `Index`, `Field`, `Call`, `MethodCall`, `Cast` (`Cast` is added by the semantic analyzer)

`tree_to_string()` prints the tree with `├──` / `└──` lines.

**Syntax errors:** `p_error` raises `CompileError('Syntax', "unexpected token ...", line)`, or
"unexpected end of file" if a `}` / `;` is missing at the end. We stop at the first syntax error
(no error recovery) to keep it simple.

---

## 3. Phase 3 — Semantic Analyzer (`semantic.py`)

**Job:** check the **meaning** (rules a grammar cannot express) and build the **symbol table**.

### Symbol table with nested scopes
* A `Scope` object has a dictionary `symbols` and a link to its `parent` scope.
* `declare()` puts a name in the current scope (error if it is already there).
* `lookup()` searches the current scope, then the parent, then the grandparent … up to the global
  scope. This gives **static (lexical) scoping**, and an inner variable can **shadow** an outer one.
* New scopes are created for: every function, every `{ block }`, every `if`/`while` body, and every
  `for` (so `for (int i ...)` is only visible inside the loop).

Symbol classes:
* `VarSymbol` – name, type, kind (`global` / `local` / `param`), array size, `ir_name`
* `FuncSymbol` – name, return type, parameters, owner class (for methods), list of locals
* `StructInfo` / `FieldInfo` – fields with their **offset** inside the struct, methods, total size

### Three passes
1. **Structs/classes** – compute every field's offset and the struct size
   (`Point {int x; int y;}` → x at offset 0, y at offset 1, size 2).
2. **Function and method signatures** – so a function can call a function written later in the
   file, and so recursion works.
3. **Globals and function bodies** in source order – every statement and expression is checked.

### Type checking rules
| Situation | Rule |
|---|---|
| `+ - * /` | both numeric; result `float` if either is float, else `int` |
| `%` | both `int` |
| `< <= > >=` | both numeric → `bool` |
| `== !=` | both numeric or both bool → `bool` |
| `&& \|\| !` | bool operands → `bool` |
| `if`, `while`, `for` condition | must be `bool` (NovaC is stricter than C: `if (1)` is an error) |
| assignment / initialization / argument / return | types must be equal, **or int → float** |
| `a[i]` | `a` must be an array, `i` must be `int`; a constant index is checked against the size |
| `p.x` | `p` must be a struct/class that has a field `x` |
| `obj.m()` | `obj` must be a class that has method `m` |
| function call | function exists, correct number and types of arguments |

**Implicit conversion (coercion):** when an `int` is used where a `float` is needed
(`float f = 3;`, passing `500` to a `float` parameter), the analyzer wraps the expression in a
`Cast` node. Later this becomes the TAC instruction `t = (float) x` and the machine instruction `ITOF`.
A `float` is **never** silently converted to `int` (that would lose data) — it is an error.

### Other checks
undeclared variable/function/type · duplicate declaration · `break`/`continue` outside a loop ·
`return` with wrong type, `return value;` in a `void` function · non-void function without any
`return` · `this` outside a class method · assigning a whole array/struct · methods inside a `struct`
(only `class` may have methods) · a struct containing itself · missing `int main()`.
Using an expression as a statement without a call (`x + 1;`) only gives a **warning**.

### Annotating the AST (needed by the next phase)
* every expression gets `.type`
* every `Var` gets `.symbol`, every `Call`/`MethodCall` gets `.func`, every `Field` gets `.field` (offset)
* every variable gets a **unique `ir_name`** in its function: if an inner block declares another `x`,
  it becomes `x_1`. Names like `t1`, `t2` are reserved for compiler temporaries, so a user variable
  called `t1` is renamed (`t1_1`).

### Classes: how methods work
A method is compiled as an ordinary function named `ClassName_method` with a hidden first parameter
`this` = the **address** of the object. `c.inc()` becomes "pass the address of `c`, call `Counter_inc`".
Fields are read through `this` (`this.count`). This is exactly how C++ implements methods.

---

## 4. Phase 4 — Intermediate Code Generation (`ir_generator.py`)

**Job:** turn the tree into a flat list of simple instructions — **Three-Address Code (TAC)**.
Each instruction has at most one operator and at most three addresses (2 operands + 1 result).
They are stored as **quadruples** `Quad(op, arg1, arg2, result)`.

| TAC | Meaning |
|---|---|
| `x = y` | copy |
| `t1 = a + b` (also `- * / % < <= > >= == !=`) | binary operation |
| `t1 = -a`, `t1 = !a`, `t1 = (float) a` | unary operation / conversion |
| `t1 = &a` | address of array/struct `a` |
| `t2 = *t1` | load from address |
| `*t1 = v` | store to address |
| `L1:` | label |
| `goto L1` | unconditional jump |
| `ifFalse c goto L1`, `if c goto L1` | conditional jumps |
| `param x` then `t = call f, n` | function call with n arguments |
| `return x` | return |
| `print x`, `print "text"`, `print_newline` | output |
| `halt` | stop the machine |

**Why TAC?** It is machine-independent (no registers), simple to optimize, and close to assembly.

### Translation schemes (syntax-directed translation)
`gen_expr(e)` returns the operand (a constant or a name) that holds the expression's value.

**Expression** `x = a + b * c`:
```
t1 = b * c
t2 = a + t1
x = t2
```

**if / else:**
```
    <code for cond → c>
    ifFalse c goto Lelse
    <then part>
    goto Lend
Lelse:
    <else part>
Lend:
```

**while:**
```
Lstart:
    <code for cond → c>
    ifFalse c goto Lend
    <body>                 (break → goto Lend, continue → goto Lstart)
    goto Lstart
Lend:
```

**for (init; cond; update) body:**
```
    <init>
Lstart:
    <cond>; ifFalse c goto Lend
    <body>                 (break → goto Lend, continue → goto Lcont)
Lcont:
    <update>
    goto Lstart
Lend:
```
A stack `self.loops` remembers the labels of the innermost loop for `break` / `continue`.

**Short-circuit `&&` / `||`:** `a && b` must not evaluate `b` when `a` is false (so
`i < n && arr[i] > 0` never reads outside the array):
```
t = a
ifFalse t goto L        ( for || :  if t goto L )
t = b
L:
```

**Arrays and struct fields use address arithmetic.** Every array/struct lives in memory; a scalar
`int`/`float`/`bool` is 1 word.
```
a[i]          t1 = &a ; t2 = t1 + i ; t3 = *t2
p.y           t1 = &p ; t2 = t1 + 1 ; t3 = *t2            (y is at offset 1)
pts[i].y      t1 = &pts ; t2 = i * 2 ; t3 = t1 + t2 ; t4 = t3 + 1 ; t5 = *t4   (Point is 2 words)
this.count    t1 = this + 0 ; t2 = *t1                    (this already holds an address)
```
`gen_address()` builds these recursively, so any combination works (`students[i].marks[k]`).

**Function calls:** all arguments are evaluated **first**, then the `param` instructions are emitted,
then `call`. (So a call inside an argument, `f(g(1), 2)`, does not mix its params with the outer call.)

**`_start`:** the generator adds a function `_start` that initializes global variables, calls `main`
and then `halt`s. The machine starts executing there.

---

## 5. Phase 5 — Code Optimization (`optimizer.py`)

All optimizations work on the TAC, so they are **machine-independent**. The passes are repeated
until nothing changes (a **fixed point**), because one optimization creates chances for another
(propagation → folding → dead code).

| # | Optimization | Before | After |
|---|---|---|---|
| 1 | Constant folding | `t1 = 3 * 4` | `t1 = 12` |
| 2 | Constant propagation | `x = 5; t1 = x + 1` | `t1 = 5 + 1` → `t1 = 6` |
| 3 | Copy propagation | `b = a; t1 = b * 3` | `t1 = a * 3` |
| 4 | Algebraic simplification | `x + 0`, `x * 1`, `x - 0`, `x / 1` | `x` |
| 5 | Strength reduction | `t = x * 2` | `t = x + x` |
| 6 | Constant conditions | `ifFalse true goto L` / `ifFalse false goto L` | removed / `goto L` |
| 7 | Copy coalescing | `t1 = a + b; x = t1` | `x = a + b` |
| 8 | Dead code elimination | result never used; code after `goto`/`return`; `goto` to the next line; unused labels | removed |

### Basic blocks — why propagation is *local*
A **basic block** is a straight sequence of instructions with one entry (the first one) and no jump
into the middle. Our propagation keeps a dictionary `known = {variable: value}` and **clears it at
every label**, because at a label control can come from several places, where the variable may have
different values. This makes the optimization **safe without data-flow analysis**.

### Safety rules (the optimizer must never change the program's output)
* **Function calls may change global variables**, so after a `call` we forget everything known about globals.
* Assignments to **global** variables are never deleted (another function may read them).
* A `call` whose result is unused is **kept** (the function may print) — only its result is dropped.
* Division by a constant zero is **not** folded, so the error still happens at run time.
* Algebraic rules only use **int** constants, so `x + 0` never changes a float into an int.
* Scalars never have their address taken (only arrays/structs do), so a store through a pointer
  can never change a scalar variable we know the value of.

**Proof that it works:** `tests/run_tests.py` runs every example with and without the optimizer and
checks the outputs are identical. The optimization report counts each optimization and shows how many
TAC instructions were removed (e.g. 45 → 18 in `04_optimization_demo.nc`).

A second, **machine-level peephole optimizer** runs in Phase 6 (see below).

---

## 6. Phase 6 — Machine Code Generation (`codegen.py`)

### The target machine: NovaVM
We designed our own simple **register machine** (like a tiny RISC CPU), because real x86/ARM code
is very hard to explain and to run on every laptop. It has:
* registers `R0`–`R7` (`R0` = return value), `SP` (stack pointer), `FP` (frame pointer)
* a memory of 65 536 words: **global variables from address 0**, then the **stack** (grows upwards)
* about 30 instructions:

| Group | Instructions |
|---|---|
| data movement | `LI` (load immediate), `LOAD`, `STORE`, `LEA` (load address), `MOV` |
| arithmetic | `ADD SUB MUL DIV MOD ADDI NEG ITOF` |
| compare (result true/false) | `SLT SLE SGT SGE SEQ SNE` ("set if less than", …), `NOT` |
| control | `JMP`, `JZ` (jump if zero/false), `JNZ`, `CALL`, `RET`, `HALT` |
| stack | `PUSH`, `POP` |
| output | `PRINT`, `PRINTS` (string), `PRINTLN` |

**Addressing modes:** `[100]` direct (globals), `[FP+2]` base+offset (locals, temporaries),
`[FP-3]` (parameters), `[R1]` register indirect (arrays/struct fields through pointers).

### Stack frames and the calling convention
```
            ...                       <- SP (next free word)
  [FP+k]    locals and temporaries
  [FP+0]    first local
  [FP-1]    saved old FP
  [FP-2]    return address
  [FP-3]    last argument
  [FP-2-n]  first argument
```
* **Caller:** `PUSH` each argument, `CALL f` (pushes the return address and jumps), then
  `ADDI SP, SP, -n` to remove the arguments. The result is in `R0`.
* **Callee prologue:** `PUSH FP` · `MOV FP, SP` · `ADDI SP, SP, framesize`
* **Callee epilogue:** `MOV SP, FP` · `POP FP` · `RET`

Because every call gets its own frame, **recursion works** (`factorial` calls itself).
Infinite recursion fills memory → "stack overflow" runtime error.

### Instruction selection
Simple and predictable — for each TAC instruction:
1. `LOAD` the operands into `R1`, `R2` (or `LI` for constants),
2. do the operation (`ADD R1, R1, R2`),
3. `STORE` the result back to its memory slot.

`t2 = n * n` becomes:
```
LOAD  R1, [FP-3]     ; n
LOAD  R2, [FP-3]     ; n
MUL   R1, R1, R2     ; t2 = n * n
STORE R1, [FP+0]     ; t2
```
Every variable and temporary gets a fixed slot in the frame. The optimizer's removed variables get no slot.

### Peephole optimization (machine level)
Looks at pairs of neighbouring instructions:
* `STORE R1, [FP+2]` followed by `LOAD R1, [FP+2]` → the load is deleted (R1 already holds the value)
* `STORE R1, [FP+2]` followed by `LOAD R2, [FP+2]` → replaced by `MOV R2, R1` (register move is cheaper than memory)

### Assembler and machine code (`vm.py`)
* **Two passes:** pass 1 records the address of every label; pass 2 decodes instructions and replaces
  label names by addresses.
* **Encoding:** every instruction becomes bytes — 1 opcode byte (e.g. `MUL` = `0x12`) + operands
  (register number, addressing-mode byte + offset, 4-byte integers, 8-byte IEEE floats).
  Example: `LOAD R1, [FP-3]` → `02 01 B0 FF FD` (opcode 02, register 1, mode B0 = FP-relative, offset −3).

### The NovaVM simulator
A classic **fetch → decode → execute** loop with a program counter `pc`:
```python
ins = program[pc]; pc += 1          # fetch
op, args = ins.op, ins.args         # decode
if op == 'ADD': R[d] = R[a] + R[b]  # execute
...
```
Runtime errors: division by zero, invalid memory address, stack overflow, and a step limit that catches
infinite loops. Both the optimizer and the VM use `operations.py`, so constant folding computes exactly
what the machine would (e.g. C-style `-7 / 2 = -3`).

---

## 7. A complete trace of one statement

Source (inside `main`): `sum = sum + arr[i];`

| Phase | Result |
|---|---|
| 1 Lexer | `ID(sum) ASSIGN ID(sum) PLUS ID(arr) LBRACKET ID(i) RBRACKET SEMI` |
| 2 Parser | `Assign(Var sum, BinOp('+', Var sum, Index(Var arr, Var i)))` |
| 3 Semantic | `sum` is a local `int`; `arr` is `int[3]`; `i` is `int` → `arr[i]` is `int` → `int + int = int` ✓ |
| 4 TAC | `t13 = &arr` · `t14 = t13 + i` · `t15 = *t14` · `t16 = sum + t15` · `sum = t16` |
| 5 Optimized | `t13 = &arr` · `t14 = t13 + i` · `t15 = *t14` · `sum = sum + t15` (copy coalescing) |
| 6 Assembly | `LEA R1,[FP+2]` (address of arr) · `LOAD R2,[FP+6]` (i) · `ADD R1,R1,R2` · `LOAD R2,[R1]` (arr[i]) · `LOAD R1,[FP+5]` (sum) · `ADD R1,R1,R2` · `STORE R1,[FP+5]` (plus STOREs of the temporaries) |
| VM | executes the bytes and updates the memory word of `sum` |

---

## 8. Design decisions (be ready to defend these)

| Decision | Why |
|---|---|
| Python + PLY | PLY is a real Lex/Yacc tool (required "compiler construction tools"); Python keeps the code short and readable. |
| LALR(1) parser with a precedence table | Same algorithm as Yacc/Bison; precedence removes ambiguity without many extra grammar rules. |
| Separate AST instead of using the parse tree | Later phases only need the meaning, not the punctuation. |
| `if`/`while` need a `bool` condition | Catches mistakes like `if (x = 1)` / `if (x)`; makes type checking clear. |
| Three-address code as IR | Standard textbook IR, machine-independent, easy to optimize and translate. |
| Address arithmetic for arrays/structs | One uniform method for `a[i]`, `p.x`, `pts[i].x`, `this.f`, nested to any depth. |
| Local (basic block) optimizations | Safe and simple to prove correct without full data-flow analysis. |
| Own virtual machine instead of x86 | We can show the machine code *and run it* on any computer, and explain every instruction. |
| Load–operate–store code generation | Very easy to verify; the peephole pass removes the worst redundancy. |

## 9. Limitations (honest answers for the viva)
* Only 1-D arrays (2-D matrices are stored in a 1-D array: index `r * N + c`).
* No strings as variables (only string literals in `print`), no `char`, no input.
* Arrays and structs cannot be passed to / returned from functions (only scalars); methods get the object by reference through `this`.
* No inheritance / constructors / access modifiers in classes.
* No runtime array bounds check (only constant indexes are checked at compile time; a wild index may produce an "invalid memory address" error).
* Local variables are not automatically initialised (like C).
* The parser stops at the first error (no error recovery).
* Register allocation is simple (every value goes through memory); a real compiler would use graph colouring.
* Optimizations are local to basic blocks (no loop-invariant code motion, no global data-flow analysis).

## 10. File-by-file summary
| File | Main classes / functions |
|---|---|
| `errors.py` | `CompileError(phase, message, line)` |
| `lexer.py` | `tokens`, `reserved`, `t_*` rules, `build_lexer()`, `tokenize()`, `tokens_to_text()` |
| `parser.py` | `precedence`, `p_*` grammar rules, `p_error()`, `parse()` |
| `ast_nodes.py` | node classes, `tree_to_string()` |
| `semantic.py` | `Scope`, `VarSymbol`, `FuncSymbol`, `StructInfo`, `SemanticAnalyzer.analyze()`, `check_stmt()`, `check_expr()`, `coerce()` |
| `ir_generator.py` | `Quad`, `IRFunction`, `IRProgram`, `IRGenerator.generate()`, `gen_stmt()`, `gen_expr()`, `gen_address()`, `gen_short_circuit()` |
| `optimizer.py` | `Optimizer.optimize()`, `propagate_and_fold()`, `simplify()`, `coalesce_copies()`, `remove_dead_assignments()`, `remove_unreachable_code()`, `remove_useless_jumps()`, `remove_unused_labels()` |
| `codegen.py` | `CodeGenerator.generate()`, `gen_function()` (frame layout), `gen_quad()` (instruction selection), `peephole()` |
| `vm.py` | `assemble()`, `encode()`, `machine_code_listing()`, `NovaVM.run()` |
| `operations.py` | `binary_op()`, `unary_op()`, C-style `c_div()` / `c_mod()` |
| `driver.py` | `compile_source()` – runs everything, returns all phase outputs |
| `novac.py` | command-line interface (argparse) |
| `gui.py` | Tkinter interface: editor + one tab per phase |
| `tests/run_tests.py` | 6 example programs × (optimized, unoptimized) + 24 error cases |
