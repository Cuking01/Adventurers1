struct Entry {
    int n;
    constexpr Entry(int x) : n(x) {}
    constexpr Entry(const Entry& other) : n(other.n + 1) {}
};
constexpr int run() {
    Entry source{8};
    auto [value] = source;
    return value + source.n;
}
static_assert(run() == 17);
int main() {
    return run();
}
