// Example 1: functions, recursion, while and for loops
int factorial(int n) {
    if (n <= 1) {
        return 1;
    }
    return n * factorial(n - 1);
}

int fib(int n) {
    int a = 0;
    int b = 1;
    int i = 0;
    while (i < n) {
        int next = a + b;
        a = b;
        b = next;
        i = i + 1;
    }
    return a;
}

int main() {
    for (int i = 1; i <= 6; i = i + 1) {
        print("factorial(", i, ") = ", factorial(i));
    }
    print("fib(10) = ", fib(10));
    return 0;
}
