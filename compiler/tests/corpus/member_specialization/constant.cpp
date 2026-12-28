template <class T> struct Score {
    constexpr int read(T n) const { return int(n) + 1; }
};
template <> constexpr int Score<int>::read(int n) const {
    return n + 5;
}
static_assert(Score<int>{}.read(3) == 8);
int main() {
    return Score<int>{}.read(4);
}
