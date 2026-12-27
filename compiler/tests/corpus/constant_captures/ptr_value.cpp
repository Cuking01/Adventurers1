constexpr auto readAt(const int* scores) {
    return [scores](int n) { return scores[n]; };
}
constexpr int run() {
    int scores[]{3, 7, 1};
    auto p = scores;
    auto read = readAt(p);
    auto other = [p]() mutable { return *++p; };
    ++p;
    int n = other();
    scores[0] += other();
    return *p * 100 + n * 10 + read(0);
}
static_assert(run() == 774);
int main() {
    return run();
}
