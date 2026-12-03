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
