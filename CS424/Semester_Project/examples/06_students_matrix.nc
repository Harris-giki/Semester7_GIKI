// Example 6: a bigger program - array of structs, matrix multiplication
// (2-D matrix stored in a 1-D array), float arithmetic, nested scopes

struct Student {
    int id;
    int marks[3];
    float average;
}

Student students[4];
int count = 0;

void addStudent(int id, int m1, int m2, int m3) {
    students[count].id = id;
    students[count].marks[0] = m1;
    students[count].marks[1] = m2;
    students[count].marks[2] = m3;
    int total = 0;
    for (int k = 0; k < 3; k = k + 1) {
        total = total + students[count].marks[k];
    }
    students[count].average = total / 3.0;
    count = count + 1;
}

int topStudent() {
    int best = 0;
    for (int i = 1; i < count; i = i + 1) {
        if (students[i].average > students[best].average) {
            best = i;
        }
    }
    return best;
}

// matrices are N x N, element (r, c) is stored at index r * N + c
int N = 3;
int A[9];
int B[9];
int C[9];

void multiply() {
    for (int r = 0; r < N; r = r + 1) {
        for (int c = 0; c < N; c = c + 1) {
            int sum = 0;
            for (int k = 0; k < N; k = k + 1) {
                sum = sum + A[r * N + k] * B[k * N + c];
            }
            C[r * N + c] = sum;
        }
    }
}

int main() {
    addStudent(101, 78, 85, 90);
    addStudent(102, 92, 88, 95);
    addStudent(103, 60, 75, 70);
    addStudent(104, 85, 91, 79);
    for (int i = 0; i < count; i = i + 1) {
        print("student ", students[i].id, " average = ", students[i].average);
    }
    int best = topStudent();
    print("top student: ", students[best].id);

    for (int i = 0; i < 9; i = i + 1) {
        A[i] = i + 1;                  // 1 2 3 / 4 5 6 / 7 8 9
        if (i % 4 == 0) {
            B[i] = 2;                  // 2 * identity matrix
        } else {
            B[i] = 0;
        }
    }
    multiply();
    print("C = A x (2*I):");
    for (int r = 0; r < N; r = r + 1) {
        print("  ", C[r * N], " ", C[r * N + 1], " ", C[r * N + 2]);
    }

    int x = 1;
    {
        int x = 2;                     // shadows the outer x (nested scope)
        print("inner x = ", x);
    }
    print("outer x = ", x);
    return 0;
}
