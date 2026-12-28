template <class Team> struct Policy {
    template <class T> static constexpr int score(T x) { return int(x) + 1; }
};
template <> template <> constexpr int Policy<int>::score(double x) {
    return int(x) + 5;
}
static_assert(Policy<int>::score(3.0) == 8);
int main() {
    int (*f)(double) = &Policy<int>::score<double>;
    return f(5.0) + Policy<int>::score(4);
}
