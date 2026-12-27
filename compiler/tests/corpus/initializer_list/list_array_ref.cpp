// Array reference deduction needs no declaration of std::initializer_list.
template <class T, unsigned N> constexpr int first(const T (&v)[N]) {
    return static_cast<int>(N) * 10 + v[0];
}
template <class T, unsigned N> constexpr int update(T (&&v)[N]) {
    v[1] += v[0];
    return static_cast<int>(N) * 10 + v[1];
}
template <class T, unsigned R, unsigned C> constexpr int grid(T (&&v)[R][C]) {
    return static_cast<int>(R * 100 + C * 10) + v[1][2];
}
constexpr int padded(const int (&v)[4]) {
    return v[0] + v[2] + v[3];
}
static_assert(first({3, 5, 8}) == 33);
static_assert(update({2, 5}) == 27);
static_assert(grid({{1, 2, 3}, {4, 5, 6}}) == 236);
static_assert(padded({9, 8}) == 9);

int main() {
    int start = 4;
    return first({start, 3}) + update({start, 8, 7}) + grid({{1, 2, 3}, {6, 5, start}}) + padded({7});
}
