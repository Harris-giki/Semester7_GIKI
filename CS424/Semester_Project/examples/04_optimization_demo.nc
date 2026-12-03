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
