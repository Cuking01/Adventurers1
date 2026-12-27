struct Counter {
    int value;
    constexpr Counter& operator++() {
        ++value;
        return *this;
    }
    constexpr Counter operator++(int) {
        auto old = *this;
        ++*this;
        return old;
    }
};
constexpr int run() {
    Counter count{2};
    const auto old = count++;
    auto& now = ++count;
    now.value += 3;
    return 10 * old.value + count.value;
}
static_assert(run() == 27);
int main() {
    return run();
}
