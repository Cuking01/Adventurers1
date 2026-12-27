int rotate(int n) {
    int a = 1;
    int b = 2;
    int c = 3;
    while (n > 0) {
        int old = a;
        a = b;
        b = c;
        c = old;
        n = n - 1;
    }
    return 100 * a + 10 * b + c;
}

int main() {
    return 1000 * rotate(5) + rotate(13);
}
