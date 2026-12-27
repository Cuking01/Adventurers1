int total;
template <class T> struct Record {
    T x;
    Record(T v) : x(v) {}
    void consume() && { total += x; }
};
int byTwo(int n) {
    return 2 * n;
}
int main() {
    Record<int> sample(7);
    Record<int>(1).consume();
    decltype(sample)(2).consume();
    Record<int>{3}.consume();
    int(a) = 4;
    int(*p) = &a;
    int (*call)(int) = byTwo;
    (void)int(a + 2);
    return total + call(*p);
}
