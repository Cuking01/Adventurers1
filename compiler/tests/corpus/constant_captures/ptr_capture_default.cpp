constexpr int run() {
    int steps[]{3, 6, 9};
    int* cursor = steps;
    auto next = [&]() { return *++cursor; };
    auto saved = [=]() { return *cursor; };
    int first = next();
    int second = next();
    return saved() * 100 + first * 10 + second;
}
static_assert(run() == 369);
int main() {
    return run();
}
