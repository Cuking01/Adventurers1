#include <initializer_list>
int live = 0, removed = 0;
struct Score {
    int n;
    Score(int x) : n(x) { ++live; }
    Score(const Score&) = delete;
    ~Score() {
        removed = removed * 10 + n;
        --live;
    }
};
using Scores = std::initializer_list<Score>;
struct Turn {
    int limit;
    Scores row;
};
const Scores& scores(const Turn& t) {
    return t.row;
}
int main() {
    int sum = 0;
    {
#if __cpp_range_based_for >= 202211L
        for (const auto& score : scores(Turn{3, {1, 2, 3}})) {
#else
        Turn t{3, {1, 2, 3}};
        for (const auto& score : scores(t)) {
#endif
            if (live != 3) return -1;
            sum += score.n;
        }
    }
    if (live != 0 || removed != 321) return -2;
    return sum * 1000 + removed;
}
