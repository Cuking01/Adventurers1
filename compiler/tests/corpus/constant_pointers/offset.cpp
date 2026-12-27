constexpr int levels[] = {1, 2, 4, 8, 16};
static_assert(&levels[2] == levels + 2);
static_assert(2 + levels == levels + 2);
static_assert(levels + 5 - &levels[1] == 4);
static_assert(&levels[1] - &levels[3] == -2);

constexpr int run() {
    auto p = levels + 5;
    int a = *--p;
    int b = p[-2];
    p -= 3;
    int c = *p++;
    return a + b + c + *p;
}
static_assert(run() == 26);
int main() {
    return run();
}
