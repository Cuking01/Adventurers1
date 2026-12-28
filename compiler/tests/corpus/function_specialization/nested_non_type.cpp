template <class Team> struct Policy {
    template <int N> constexpr int score(int n) const { return n + N; }
};
template <> template <> constexpr int Policy<int>::score<5>(int n) const {
    return n * 5;
}
static_assert(Policy<int>{}.score<5>(3) == 15);
int main() {
    return Policy<int>{}.score<5>(4) + Policy<int>{}.score<2>(1);
}
