class Policy {
    int bonus = 7;
    template <class T> int score(T x);

  public:
    int run() { return score(3); }
};
template <class U> int Policy::score(U x) {
    return int(x) + bonus;
}
int main() {
    return Policy{}.run();
}
