// Example 2: arrays, nested loops, bubble sort, global variables
int size = 8;
int data[8];

void fill() {
    data[0] = 42; data[1] = 7;  data[2] = 19; data[3] = 3;
    data[4] = 88; data[5] = 21; data[6] = 1;  data[7] = 56;
}

void show() {
    for (int i = 0; i < size; i = i + 1) {
        print("  data[", i, "] = ", data[i]);
    }
}

void bubbleSort() {
    for (int i = 0; i < size - 1; i = i + 1) {
        for (int j = 0; j < size - 1 - i; j = j + 1) {
            if (data[j] > data[j + 1]) {
                int temp = data[j];
                data[j] = data[j + 1];
                data[j + 1] = temp;
            }
        }
    }
}

int sum() {
    int total = 0;
    for (int i = 0; i < size; i = i + 1) {
        total = total + data[i];
    }
    return total;
}

int main() {
    fill();
    print("Before sorting:");
    show();
    bubbleSort();
    print("After sorting:");
    show();
    print("Sum = ", sum());
    float avg = sum() / 8.0;
    print("Average = ", avg);
    return 0;
}
