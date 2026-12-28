template <class Team> struct Group {};
template <class Team> struct Group<Team*> {
    template <class Score> struct Entry {
        Score n = 1;
    };
    static constexpr int score() { return Entry<int>{}.n; }
};
template <> template <> struct Group<int*>::Entry<int> {
    int n = 8;
};
static_assert(Group<int*>::score() == 8);
int main() {
    return Group<int*>::score() + Group<double*>::score();
}
