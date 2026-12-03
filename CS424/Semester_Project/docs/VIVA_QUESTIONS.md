# Viva Preparation — NovaC Compiler

The instructor said the viva decides the grade, and that **every member must be able to explain the
project and their own part**. Prepare in this order:

1. Every member can **run the demo** (GUI + CLI + tests) without help.
2. Every member can answer **Part A** (general) and **Part I** (demo tasks).
3. Each member knows **their own phase** in detail (Parts B–H) and can open the file and point to the code.

Tip: when you answer, **open the file and show the function**. "Here, in `semantic.py`, `check_expr`
handles `BinOp`…" is much stronger than a memorised answer.

---

## Part A — General / whole project

**Q1. What is a compiler? How is it different from an interpreter?**
A compiler translates the whole source program into another language (usually machine code) *before*
it runs. An interpreter executes the source directly, statement by statement. NovaC is a compiler: it
produces NovaVM machine code; the NovaVM then executes that machine code (like a CPU would).

**Q2. What are the phases of your compiler?**
Lexical analysis → syntax analysis → semantic analysis → intermediate code generation → code
optimization → machine code generation. Then our assembler encodes the assembly as bytes and the NovaVM runs it.
The symbol table and error handling are used by all phases.

**Q3. What is the front end and the back end?**
Front end = lexer, parser, semantic analyzer (depends on the *source* language). Back end = code generator
(depends on the *target* machine). The intermediate code connects them; the optimizer works on it.

**Q4. Why is your compiler "unique"? What is the source language?**
NovaC is our own C-like language with our own grammar: `int/float/bool/void`, arrays, structs, classes
with methods and `this`, functions with recursion, `if/else`, `while`, `for`, `break`, `continue`,
short-circuit `&&`/`||`, `print`. The target is our own register machine NovaVM.

**Q5. Which compiler construction tools did you use?**
PLY (Python Lex-Yacc). `ply.lex` generates the lexer from regular expressions; `ply.yacc` generates an
LALR(1) parser from BNF grammar rules — same idea as Lex and Yacc/Bison for C.

**Q6. Why Python?**
Readable, fast to develop, has PLY. Speed of the compiler itself doesn't matter for small programs.

**Q7. How do you show that your compiler is correct?**
`tests/run_tests.py`: 6 example programs are compiled with and without optimization and their output must
match the expected output; 24 wrong programs check that each error is caught by the right phase. 30/30 pass.

**Q8. What is a pass? How many passes does your compiler make?**
A pass is one full read of the program (or its representation). Lexer+parser run together (the parser
asks the lexer for tokens on demand), semantic analysis makes 3 passes over the AST, then IR generation,
several optimizer passes (repeated until nothing changes), code generation, peephole, and a 2-pass assembler.

**Q9. Show the output of each phase for one program.**
GUI → choose `00_report_sample.nc` → Compile & Run → go through the tabs. Or
`python novac.py examples/00_report_sample.nc`.

---

## Part B — Lexical analysis (`lexer.py`)

**Q10. What does the lexer do?** Converts the character stream into tokens, removes whitespace and
comments, keeps line numbers, reports illegal characters.

**Q11. Token vs lexeme vs pattern?** Token = category (`ID`, `INT_LIT`). Lexeme = the actual text
(`count`, `42`). Pattern = the rule/regex describing the lexemes of a token (`[A-Za-z_][A-Za-z0-9_]*`).

**Q12. How are keywords recognised?** `t_ID` matches every word, then looks it up in the `reserved`
dictionary. If found, the token type becomes the keyword (`WHILE`); otherwise `ID`. This is simpler than a
separate regex per keyword and avoids `whilex` being split.

**Q13. Why is `==` not read as two `=`?** PLY sorts string rules by regex length (longest first), so the
longest possible match wins — the *maximal munch* rule.

**Q14. Why is the float rule written before the int rule?** Function rules are tried in order. If INT were
first, `3.14` would become `3`, then `.` and `14`.

**Q15. How are comments handled?** A rule that matches them returns nothing, so the token is discarded.
Block comments also add their newlines to the line counter.

**Q16. What lexical errors can you detect?** Illegal character (`@`, `#`, `$`), identifier starting with
a digit (`2abc`), unterminated string, unterminated `/*` comment.

**Q17. How does a lexer work internally?** Regular expressions are converted into a finite automaton
(NFA → DFA). PLY combines all our regexes into one big master regex using Python's `re` module and finds
which named group matched.

**Q18. What are regular expressions and why are they enough for tokens?** Tokens are regular languages
(no nesting). Regular expressions / finite automata recognise regular languages. Nesting like balanced
parentheses needs a context-free grammar — that's why we need a parser.

---

## Part C — Syntax analysis (`parser.py`, `ast_nodes.py`)

**Q19. What does the parser do?** Checks that the token sequence follows the grammar and builds the AST.

**Q20. What kind of parser is yours?** Bottom-up **LALR(1)** shift-reduce parser generated by PLY yacc.

**Q21. Explain shift and reduce.** Shift: push the next input token onto the stack. Reduce: when the top of
the stack matches the right-hand side of a production, pop it and push the left-hand side (and run the
semantic action that builds the AST node). Accept when the stack holds the start symbol and input is empty.

**Q22. What does LALR(1) mean?** Look-Ahead LR with 1 token of lookahead. LR = reads input Left-to-right,
builds a Rightmost derivation in reverse. LALR merges LR(1) states with the same core, giving much smaller
tables than canonical LR(1) while handling almost all programming-language grammars.

**Q23. Top-down vs bottom-up?** Top-down (LL, recursive descent) starts from the start symbol and predicts
productions; cannot handle left recursion. Bottom-up (LR) starts from the tokens and reduces to the start
symbol; handles left recursion and a larger class of grammars.

**Q24. Your grammar is left-recursive (`decl_list : decl_list decl`). Is that a problem?** Not for LR
parsers — left recursion is actually preferred because the stack stays small. It would be a problem for an
LL/recursive-descent parser.

**Q25. What is an ambiguous grammar? How did you handle it?** A grammar where one sentence has two parse
trees, e.g. `1 + 2 * 3` with `expr → expr + expr | expr * expr`. We used PLY's `precedence` table: `*`
binds tighter than `+`, all binary operators are left-associative.

**Q26. What is the dangling-else problem and your solution?** In `if (a) if (b) s1; else s2;` the `else`
could belong to either `if`. We gave the no-else rule precedence `IFX` lower than `ELSE`, so the parser
shifts the `else` → it attaches to the nearest `if` (C rule).

**Q27. Does your grammar have conflicts?** No — PLY reports 0 shift/reduce and 0 reduce/reduce conflicts.

**Q28. How does `%prec UMINUS` work?** The rule `expr → MINUS expr` gets the precedence of `UMINUS` (higher
than `*`), so `-a * b` means `(-a) * b`, even though binary minus has low precedence.

**Q29. Parse tree vs AST?** The parse tree (concrete syntax tree) has a node for every grammar symbol including
`;`, `(`, `)`. The AST keeps only meaningful structure: e.g. `(a + b)` is just `BinOp('+', a, b)`.

**Q30. How does the parser deal with errors?** `p_error` raises a `Syntax` error with the token and line, or
"unexpected end of file". We stop at the first error (panic-mode recovery would be a possible improvement).

**Q31. How are declarations like `Point p;` and statements like `p.x = 1;` told apart?** After the first `ID`
the parser looks at the next token: another `ID` → reduce the first to `type`; `.`/`=`/`[`/`(` → it's an expression. One lookahead token is enough.

**Q32. What is BNF / a context-free grammar?** A set of productions `A → α` with terminals (tokens) and
non-terminals. Context-free = the left side is a single non-terminal. Show the grammar in `CODE_EXPLANATION.md` §2.

---

## Part D — Semantic analysis (`semantic.py`)

**Q33. Why do we need semantic analysis if the parser accepted the program?** The grammar can't check
meaning: `int x = true;` and using an undeclared variable are grammatically correct.

**Q34. What is a symbol table? How is yours implemented?** A data structure storing information about
names (type, kind, size, scope). Ours is a chain of `Scope` objects, each a Python dictionary with a
`parent` link. `lookup` searches outward to the global scope.

**Q35. What is scope? Static vs dynamic scoping?** The region where a name is visible. NovaC uses static
(lexical) scoping: a name refers to the nearest enclosing declaration in the source text. Dynamic scoping
would use the most recent declaration at run time.

**Q36. What happens with `int x = 1; { int x = 2; }`?** Allowed: the inner `x` is in a new scope and shadows
the outer one. In the IR the inner one is renamed `x_1` so both can live in the same stack frame.

**Q37. What type checks do you do?** (See table in `CODE_EXPLANATION.md` §3.) Arithmetic needs numbers,
`%` needs ints, logical operators need bools, conditions must be bool, assignment/argument/return types must
match, array index must be int, field must exist, function argument count/types.

**Q38. What is type coercion? Where do you do it?** Automatic conversion of a value to another type. We allow
`int → float` only (widening, no data lost). The analyzer inserts a `Cast` node; it becomes `(float) x` in TAC and
`ITOF` in machine code. `float → int` is an error because it would lose the fraction.

**Q39. Why three passes?** Pass 1 lays out structs (sizes needed for variables). Pass 2 collects function
signatures so calls to functions defined later and recursive calls work. Pass 3 checks bodies.

**Q40. How do you check that `break` is inside a loop?** A counter `loop_depth` is incremented when entering
a loop body and decremented when leaving. `break` with `loop_depth == 0` is an error.

**Q41. What is a "decorated / annotated AST"?** The AST after semantic analysis: every expression has
`.type`, every variable use points to its symbol, calls point to their function symbol, fields store their offset.

**Q42. How are struct field offsets calculated?** Fields are placed one after another; each scalar is one
word, an array field takes `size × element size`, a struct field takes the struct's size.
`struct Student { int id; int marks[3]; float average; }` → id@0, marks@1..3, average@4, size 5.

**Q43. How are classes/methods implemented?** A method `inc` of class `Counter` becomes a normal function
`Counter_inc(this, ...)` where `this` is the address of the object. `c.inc()` passes `&c` as the first argument.

---

## Part E — Intermediate code (`ir_generator.py`)

**Q44. What is intermediate code? Why not go directly to machine code?** A machine-independent representation
between the AST and machine code. It makes optimization easier and lets you retarget the compiler to another CPU by
changing only the back end (M languages × N machines needs M + N parts instead of M × N).

**Q45. What is three-address code?** Instructions with at most one operator and three addresses, e.g.
`t1 = a + b`. Complex expressions are broken up using temporaries.

**Q46. Quadruples vs triples vs indirect triples?** Quadruple = (op, arg1, arg2, result) with explicit result
names — we use these (`Quad` class). Triples have no result field; results are referred to by instruction
number (hard to reorder). Indirect triples use a list of pointers to triples.

**Q47. What are temporaries and labels?** Temporaries `t1, t2…` hold intermediate results. Labels `L1, L2…`
mark jump targets. `new_temp()` / `new_label()` generate fresh ones.

**Q48. Show the TAC for `while (i < n) i = i + 1;`**
```
L1:  t1 = i < n
     ifFalse t1 goto L2
     t2 = i + 1
     i = t2
     goto L1
L2:
```

**Q49. How are `break` and `continue` translated?** A stack holds (continue-label, break-label) of each
loop. `break` → `goto` break-label; `continue` → `goto` continue-label (in a `for` loop that is the update part).

**Q50. What is short-circuit evaluation and how do you generate it?** In `a && b`, `b` is evaluated only
if `a` is true. We generate `t = a; ifFalse t goto L; t = b; L:`. This is why `i < 4 && arr[i] > 0` is safe
(example 05).

**Q51. How is `a[i]` translated?** `t1 = &a; t2 = t1 + i; t3 = *t2`. If elements are bigger than one word
(array of structs), the index is first multiplied by the element size.

**Q52. How is a function call translated?** Arguments are evaluated into temporaries, then `param` for each,
then `t = call f, n`. Methods get an extra first `param` (address of the object).

**Q53. What is syntax-directed translation?** Generating code by attaching translation rules to grammar
constructs / AST nodes: each node type has its own code template (see `gen_stmt` / `gen_expr`).

---

## Part F — Optimization (`optimizer.py`)

**Q54. What optimizations did you implement?** Constant folding, constant propagation, copy propagation,
algebraic simplification, strength reduction, constant-condition elimination, copy coalescing, dead code
elimination (unused results, unreachable code, useless jumps, unused labels), plus peephole optimization on the machine code.

**Q55. Give an example of each.** Run `python novac.py examples/04_optimization_demo.nc --ir --opt` and
explain line by line (the comments in that file say which optimization applies).

**Q56. What is a basic block? Why do you care?** A maximal sequence of instructions with one entry and one
exit — no labels inside, no jumps out except at the end. Inside a basic block we know exactly which instruction
ran before, so propagating values is safe. We reset our knowledge at every label.

**Q57. Local vs global optimization?** Local = within one basic block (ours). Global = across blocks using
data-flow analysis on the control flow graph (e.g. reaching definitions, live variables). Global is more
powerful but more complex.

**Q58. Why don't you propagate global variables across a function call?** The called function might change the
global. After a `call` we forget what we knew about globals.

**Q59. Why don't you remove an unused function call?** The function may have side effects (printing,
changing globals). We only drop its unused result.

**Q60. What is strength reduction?** Replacing an expensive operation with a cheaper equivalent one:
`x * 2 → x + x`.

**Q61. How do you know the optimizer did not break anything?** Every test program is run with and without
optimization; outputs must be identical. The optimizer also uses the same arithmetic functions as the VM
(`operations.py`), so folding gives exactly the run-time result.

**Q62. Why repeat the passes until nothing changes?** One optimization enables another: propagation creates
constant expressions → folding → now a condition is constant → unreachable code → dead assignments.

**Q63. What is peephole optimization?** Looking at a small window (2 instructions) of the target code and
replacing patterns with better ones: `STORE R1,[x]; LOAD R1,[x]` → remove the load; `STORE R1,[x]; LOAD R2,[x]` → `MOV R2, R1`.

**Q64. What other optimizations could be added?** Common subexpression elimination, loop-invariant code motion,
induction-variable elimination, register allocation by graph colouring, inlining, global data-flow analysis.

---

## Part G — Code generation, assembler, VM (`codegen.py`, `vm.py`)

**Q65. What is your target machine?** NovaVM — our own register machine: 8 general registers, SP, FP,
65 536 words of memory, about 30 instructions, four addressing modes.

**Q66. Why not real x86/ARM assembly?** It would need a real assembler/linker and OS conventions, would not run
on every member's laptop the same way, and would be much harder to explain. NovaVM has the same concepts (registers,
stack frames, calling convention, addressing modes, opcodes) and lets us run and show the machine code.

**Q67. What is "machine code" in your project?** The assembler encodes every instruction as bytes: an opcode byte and
encoded operands. The "Machine Code" tab / `--machine` shows the hex bytes (e.g. `12 01 01 02` = `MUL R1, R1, R2`).

**Q68. What is a stack frame / activation record? Draw yours.** The memory a function call uses: arguments,
return address, saved FP, locals and temporaries. (Draw the diagram from `CODE_EXPLANATION.md` §6.)

**Q69. Explain the calling convention.** Caller pushes args, `CALL` pushes return address and jumps; callee prologue
`PUSH FP; MOV FP, SP; ADDI SP, SP, size`; result in `R0`; epilogue `MOV SP, FP; POP FP; RET`; caller pops args.

**Q70. Why do parameters have negative offsets?** They were pushed by the caller before the return address and saved
FP, so they are *below* the frame pointer: first of n params is at `FP-2-n`.

**Q71. How does recursion work?** Each call creates a new frame on the stack, so each `factorial(n)` has its own `n`.
Too deep recursion → stack overflow runtime error.

**Q72. What is instruction selection? Register allocation?** Instruction selection = choosing machine instructions
for each IR instruction (our `gen_quad`). Register allocation = deciding which values live in registers. Ours is
simple: every variable has a memory slot; registers are used only within one TAC instruction (R1, R2), and
the peephole pass removes redundant loads.

**Q73. What are addressing modes? Which do you use?** Ways to specify an operand's location: immediate (`LI R1, 5`),
direct `[100]` (globals), base+offset `[FP+2]` (locals/params), register indirect `[R1]` (pointers for arrays/fields).

**Q74. How does the assembler resolve labels? What is a two-pass assembler?** Pass 1 records the instruction address of
each label; pass 2 replaces label names in `JMP`/`JZ`/`CALL` with addresses. Two passes are needed for forward jumps.

**Q75. Explain the VM's main loop.** Fetch the instruction at `pc`, increment `pc`, decode its opcode and operands,
execute (update registers/memory/pc). Repeat until `HALT`.

**Q76. Where are global variables stored?** At fixed addresses starting from 0 (listed at the top of the assembly).
The stack starts right after them.

**Q77. What runtime errors can occur?** Division by zero, invalid memory address (e.g. bad array index), stack overflow,
and a step limit for infinite loops.

---

## Part H — Language-feature questions

**Q78. How are integer division and modulo done?** Like C: truncate toward zero (`-7 / 2 = -3`, `-7 % 2 = -1`).
`int / int` gives an int; if either side is float, float division.

**Q79. Can a function return a struct or take an array?** No — only scalars (int/float/bool). Methods receive their
object by reference through `this`. (Limitation; extension: pass addresses like `this`.)

**Q80. Are local variables initialised?** No, like C. Globals start at 0 because VM memory starts at 0.

**Q81. Is there array bounds checking?** At compile time for constant indexes (`a[5]` on `int a[3]`). Not at run time
(would need a check instruction before every access — an easy extension).

**Q82. How would you add a new operator, e.g. `++`?** Lexer: add token `INCR`. Parser: rule `statement → postfix INCR ;`
building `Assign(target, BinOp('+', target, IntLit 1))` (desugaring) — no change needed in later phases.

**Q83. How would you add a `do-while` loop?** Keyword in lexer, grammar rule in parser, AST node, semantic check of the
condition, TAC template `Lstart: body; cond; if c goto Lstart`.

**Q84. How would you target a real CPU (e.g. x86)?** Only `codegen.py` changes: map each TAC instruction to x86
instructions (`mov`, `add`, `imul`, `cmp`/`setl`, `jmp`, `call`), use `rbp`/`rsp` for frames, and print via a C library call.

---

## Part I — Demo tasks the examiner may ask (practise these!)

1. **"Write a small program and compile it."** e.g. sum of 1..10 with a `for` loop — type it into the GUI and run.
2. **"Make a lexical / syntax / semantic error."** Remove a `;` (syntax), write `int x = true;` (semantic), type `@` (lexical). Show the red line.
3. **"Show me the TAC for this if statement"** → TAC tab; point at `ifFalse` and labels.
4. **"Turn off the optimizer — what changes?"** Untick *Optimize*: compare the TAC tab, the instruction counts, and the "machine instructions executed" in the status bar.
5. **"Where in the code is X?"** Know the file for each phase (README §6) and the main function names (`CODE_EXPLANATION.md` §10).
6. **"Trace this statement through all phases"** — practise with `sum = sum + arr[i];` (`CODE_EXPLANATION.md` §7).
7. **"Explain this assembly instruction / these bytes"** — pick a line from the Machine Code tab and decode it
   (opcode byte, register numbers, `B0` = FP-relative mode + 2-byte offset).
8. **"Add a small feature live"** — e.g. a new keyword or operator. Know the order: lexer → parser → AST → semantic → IR (→ VM).

## Part J — Questions about your contribution
* What part did *you* write? Which function was the hardest? Why?
* What bug did you face and how did you fix it? (Examples we hit: the order of the int/float token rules;
  making the optimizer forget globals after calls; temporaries colliding with a user variable named `t1`,
  solved by renaming in the semantic analyzer.)
* If you had two more weeks, what would you add? (Runtime bounds checks, register allocation,
  global data-flow optimizations, inheritance, strings.)
