struct Counter {
    int n;
    constexpr int operator[](int i) { return n += i; }
    constexpr int operator()() { return ++n; }
};
constexpr int count() {
    Counter next{3};
    int score = sizeof(next[2]) == sizeof(next()) ? 1 : 0;
    if (score || next[1]) ++score;
    return score * 10 + next.n;
}
static_assert(count() == 23);
int main() {
    return count();
}
