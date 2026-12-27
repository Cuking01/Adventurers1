int main() {
    int state = 5, delta = 3;
    auto step = [=](int n) mutable {
        auto invoke = [&, weight = delta](int arg) {
            state += arg * weight;
            return state;
        };
        return invoke(n);
    };
    state = 1;
    delta = 10;
    int a = step(2);
    int b = step(1);
    return 100 * a + 10 * b + state;
}
