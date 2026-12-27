namespace team {
template <class T> struct Score {
    T value;
};
template <class T> constexpr bool operator<(Score<T> a, Score<T> b) {
    return a.value < b.value;
}
template <class T> constexpr Score<T> operator+(Score<T> a, int b) {
    return Score<T>{a.value + b};
}
template <class T> constexpr int rank(Score<T> a) {
    return a.value * 10;
}
} // namespace team
static_assert(team::Score<int>{2} < team::Score<int>{4});
static_assert(rank(team::Score<int>{4} + 1) == 50);
int main() {
    team::Score<int> a{6}, b{7};
    return (a < b) ? rank(a + 2) : rank(b);
}
