template <class Team> class Group {
    template <class Score> struct Entry;

  public:
    static int score() { return Entry<int>{}.n; }
};
template <> template <> struct Group<int>::Entry<int> {
    int n = 6;
};
int main() {
    return Group<int>::score();
}
