struct Base {
    template <class T> static int score(T x) { return x * 2; }
};
struct Policy : Base {
    auto make() {
        return [](int n) { return score(n); };
    }
};
int main() {
    return Policy{}.make()(5);
}
