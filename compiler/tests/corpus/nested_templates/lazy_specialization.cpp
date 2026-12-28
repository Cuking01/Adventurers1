template <class Team> struct Group {
    template <class Score> struct Scale {
        static constexpr Score score(Score n) { return n; }
    };
    static constexpr int read(int n) { return Scale<int>::score(n); }
};
template <> template <> struct Group<int>::Scale<int> {
    static constexpr int score(int n) { return n * 3; }
};
static_assert(Group<int>::read(5) == 15);
int main() {
    return Group<int>::read(7) + Group<double>::read(5);
}
