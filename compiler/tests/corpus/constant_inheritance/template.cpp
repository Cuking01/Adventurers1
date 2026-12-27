template <class T> struct Score {
    int gain;
    constexpr int rank(T value) const { return int(value * gain); }
};
template <class... T> struct Strategies : Score<T>... {
    using Score<T>::rank...;
};
constexpr int run() {
    Strategies<int, double> s{{2}, {6}};
    return s.rank(6) * 10 + s.rank(2.5);
}
static_assert(run() == 135);
int main() {
    return run();
}
