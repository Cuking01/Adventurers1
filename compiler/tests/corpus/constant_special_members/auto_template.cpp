struct Tag {
    int n;
    constexpr Tag(int x) : n(x) {}
    template <class T> explicit constexpr Tag(T& source) : n(source.n + 7) {}
};
constexpr Tag& current(Tag& t, int& reads) {
    ++reads;
    return t;
}
constexpr int score() {
    int reads = 0;
    Tag a(1);
    auto direct{current(a, reads)};
    auto indirect = current(a, reads);
    return direct.n * 100 + indirect.n * 10 + reads;
}
static_assert(score() == 812);
int main() {
    return score();
}
