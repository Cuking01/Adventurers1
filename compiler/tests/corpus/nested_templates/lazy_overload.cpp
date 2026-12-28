template <class T> struct Scoring {
    int score(T x) const { return x + 1; }
    template <class U> int score(U x) const { return 2 * int(x); }
};
int main() {
    Scoring<int> table;
    return table.score(5) + table.score(3.5);
}
