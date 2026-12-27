int main() {
    int n = 3;
    auto shift = [n]<class T>(T x) -> T { return x + n; };
    n = 8;
    int m = shift(4);
    double y = shift(1.5);
    return m * 100 + int(y * 10) + shift(0);
}
