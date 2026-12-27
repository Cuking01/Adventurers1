int step() {
    static int count = 1;
    static int& ref = count;
    auto increment = [] { return ++ref; };
    int (*callback)() = increment;
    auto read = [=] {
        auto nested = [&] { return count; };
        return nested();
    };
    int n = callback();
    return 10 * n + read();
}
int main() {
    int a = step();
    return 100 * a + step();
}
