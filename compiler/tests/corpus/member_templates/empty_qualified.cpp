struct Stats {
    static constexpr int level(int n) { return n; }
    template <class T> static constexpr int level(T n) { return 3 * n; }
};
template <class T> constexpr int query(T item) {
    return T::template level<>(2) + item.template level<>(3);
}
constexpr int test() {
    return query(Stats{}) + Stats::level(4);
}
static_assert(test() == 19);
int main() {
    return test();
}
