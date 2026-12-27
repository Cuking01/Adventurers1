template <class T> int count(T value) {
    static int n = 0;
    return n += int(value);
}
template <> int count(int value) {
    static int n = 1;
    return n *= value;
}
int main() {
    int a = count(2);
    int b = count<int>(5);
    int c = count(4.0);
    return 100 * a + 10 * b + c;
}
