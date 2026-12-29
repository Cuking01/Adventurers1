constexpr int weight(const int&) { return 10; }
struct Step {
    int value;
    constexpr int width() const { return 3; }
};

constexpr int power(const Step& step) { return step.width(); }

int run(int x) {
    Step value{x};
    static_assert(weight(x) == 10);
    constexpr int bonus = power(value);
    return x + bonus;
}
int main() { return run(39); }
