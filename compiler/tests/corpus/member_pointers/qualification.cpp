struct Pair {
    int x, y;
};
int read(const int Pair::*member, const Pair& v) {
    return v.*member;
}
int read(bool, const Pair&) {
    return 100;
}
struct Selector {
    int Pair::*choice;
    int& operator()(Pair& v) const { return v.*choice; }
};
int main() {
    Selector s{&Pair::x};
    Pair p{3, 4};
    s(p) += 3;
    int Pair::*const m = &Pair::y;
    auto get = [m](const Pair& a) { return a.*m; };
    return get(p) + read(s.choice, p) + Pair{7, 9}.*m;
}
