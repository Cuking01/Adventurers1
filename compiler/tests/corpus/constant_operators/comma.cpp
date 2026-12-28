namespace rules {
struct Row {
    int mask;
    constexpr Row& operator,(int bit) & {
        mask |= bit;
        return *this;
    }
};
struct Column {
    int bit;
};
constexpr int operator,(const Row& r, Column c) {
    return r.mask * 10 + c.bit;
}
template <class... T> constexpr Row collect(T... bits) {
    Row r{0};
    (r, ..., bits);
    return r;
}
} // namespace rules
constexpr int score() {
    auto row = rules::collect(1, 2, 4);
    auto& alias = (row, 8);
    return (alias, rules::Column{3});
}
static_assert(score() == 153);
int main() {
    return score();
}
