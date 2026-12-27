int main() {
    int total = 7;
    auto calc = [&](int n, auto... x) {
        total += (n + ... + x);
        return total;
    };
    int a = calc(2);
    int b = calc(1, 2, 3);
    return a * 10 + b;
}
