struct Scale {
    int n;
    Scale(const auto& x) : n(int(x)) {}
    int operator()(auto x) const { return int(x*n); }
    static int score(auto&& scorer, auto v) { return scorer(v); }
};
template<class T> struct Box {
    T item;
    int map(const auto& f) const { return f(item); }
};
int main() {
    Scale double_it(2.0);
    Box<int> box{7};
    auto plus = [](int x) { return x + 3; };
    return box.map(plus) + box.map(double_it) + Scale::score(double_it, 3.5);
}
