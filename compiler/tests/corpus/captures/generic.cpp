int main() {
    int offset = 2;
    auto make = [=](auto initial) {
        return [=, current = initial](auto step) mutable { return current += step + offset; };
    };
    auto ints = make(1);
    auto reals = make(1.5);
    int a = ints(3);
    int b = ints(1);
    double c = reals(2.5);
    return 100 * a + 10 * b + int(c);
}
