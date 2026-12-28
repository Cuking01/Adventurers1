extern int left(int);
extern int right(int);
int decide(int n) {
    int a = left((n & 1) ^ 1);
    int b = right(n & 1);
    return a * 100 + b;
}
