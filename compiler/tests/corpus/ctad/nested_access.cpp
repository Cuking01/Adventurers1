template <class T> class Team {
    template <class U> struct Score {
        U amount;
        explicit Score(U n) : amount(n) {}
    };
    friend int bonus();

  public:
    static int base() {
        Score s(5);
        return s.amount;
    }
};
int bonus() {
    Team<int>::Score s(9);
    return s.amount;
}
int main() {
    return Team<int>::base() + bonus();
}
