// Example 3: structs, classes with methods, arrays of structs
struct Point {
    int x;
    int y;
}

class BankAccount {
    int id;
    float balance;

    void deposit(float amount) {
        this.balance = this.balance + amount;
    }

    bool withdraw(float amount) {
        if (amount > this.balance) {
            return false;
        }
        this.balance = this.balance - amount;
        return true;
    }

    float getBalance() {
        return this.balance;
    }
}

class Counter {
    int count;
    int history[5];

    void reset() { this.count = 0; }

    void inc() {
        if (this.count < 5) {
            this.history[this.count] = this.count * 10;
        }
        this.count = this.count + 1;
    }
}

int distance2(int x1, int y1, int x2, int y2) {
    int dx = x2 - x1;
    int dy = y2 - y1;
    return dx * dx + dy * dy;
}

int main() {
    Point p;
    p.x = 3;
    p.y = 4;
    print("p = (", p.x, ", ", p.y, ")");
    print("squared distance from origin = ", distance2(0, 0, p.x, p.y));

    Point path[3];
    for (int i = 0; i < 3; i = i + 1) {
        path[i].x = i;
        path[i].y = i * i;
    }
    for (int i = 0; i < 3; i = i + 1) {
        print("path[", i, "] = (", path[i].x, ", ", path[i].y, ")");
    }

    BankAccount acc;
    acc.id = 1001;
    acc.balance = 0.0;
    acc.deposit(500);
    acc.deposit(250.5);
    bool ok = acc.withdraw(1000);
    print("withdraw 1000 ok? ", ok);
    ok = acc.withdraw(100);
    print("withdraw 100 ok? ", ok);
    print("account ", acc.id, " balance = ", acc.getBalance());

    Counter c;
    c.reset();
    for (int k = 0; k < 7; k = k + 1) {
        c.inc();
    }
    print("counter = ", c.count, ", history[3] = ", c.history[3]);
    return 0;
}
