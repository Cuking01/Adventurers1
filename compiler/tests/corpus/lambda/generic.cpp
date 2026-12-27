int main() {
    auto ratio = [](auto x, auto y) { return x / y; };
    int a = ratio(7, 2);
    double b = ratio(7, 2.0);
    double c = ratio(5.0, 4);
    return a * 100 + int(b * 10) + int(c * 4);
}
