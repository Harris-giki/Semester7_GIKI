// Example 5: break, continue, && and || (short-circuit), % operator
bool isPrime(int n) {
    if (n < 2) {
        return false;
    }
    for (int d = 2; d * d <= n; d = d + 1) {
        if (n % d == 0) {
            return false;
        }
    }
    return true;
}

int gcd(int a, int b) {
    while (b != 0) {
        int r = a % b;
        a = b;
        b = r;
    }
    return a;
}

int main() {
    int count = 0;
    int n = 0;
    while (true) {
        n = n + 1;
        if (!isPrime(n)) {
            continue;
        }
        print("prime #", count + 1, ": ", n);
        count = count + 1;
        if (count == 8) {
            break;
        }
    }
    print("gcd(84, 36) = ", gcd(84, 36));

    int arr[4];
    int i = 4;
    // short-circuit: arr[i] is NOT evaluated when i < 4 is false
    if (i < 4 && arr[i] > 0) {
        print("unexpected");
    } else {
        print("short-circuit && worked");
    }
    if (i == 4 || arr[i] > 0) {
        print("short-circuit || worked");
    }
    print("-7 / 2 = ", -7 / 2, ", -7 % 2 = ", -7 % 2, ", 7.0 / 2 = ", 7.0 / 2);
    return 0;
}
