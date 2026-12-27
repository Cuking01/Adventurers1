int starts = 0;
int next(int a) {
    static int state = (++starts) * a;
    return ++state;
}

int main() {
    int a = next(3);
    int b = next(8);
    return 10000 * starts + 100 * a + b;
}
