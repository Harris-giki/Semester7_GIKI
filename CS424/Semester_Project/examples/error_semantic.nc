// Semantic error: a bool cannot be added to an int
int main() {
    int x = 5;
    bool flag = true;
    int y = x + flag;
    return 0;
}
