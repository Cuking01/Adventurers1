template <class T, class U = T, int Count = 2> struct Pair;
template <typename V = int, typename W, int Size> struct Pair;
using Stored = Pair<>;
template <class Left, class Right, int N> struct Pair {
    Left initial;
    Right values[N];
};
template <class, class, int> struct Pair;

constexpr int sum(const Pair<int, int, 2>& p) {
    return p.initial + p.values[0] + p.values[1];
}

constexpr Stored sample{6, {9, 5}};
static_assert(sum(sample) == 20);
int main() {
    Pair<> saved{2, {1, 7}};
    return sum(saved) + sum(sample);
}
