struct Counter {
    int value;
};

constexpr Counter take(Counter& source) {
    Counter previous = source;
    source.value += 2;
    return previous;
}
constexpr int run() {
    Counter state{5};
    auto first = take(state);
    const auto& second = take(state);
    ++first.value;
    return first.value * 100 + second.value * 10 + state.value;
}
static_assert(run() == 679);
int main() {
    return run();
}
