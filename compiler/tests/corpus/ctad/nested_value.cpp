template <class T> struct Team {
    template <class U> struct Score {
        U value;
        explicit Score(U n) : value(n) {}
    };
};
int main() {
    int points = 7;
    int value = Team<int>::Score(++points).value;
    return 10 * points + value;
}
