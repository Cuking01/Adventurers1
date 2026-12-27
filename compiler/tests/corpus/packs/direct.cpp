struct Point {
    int value;
    Point(int x, int y) : value(x * 10 + y) {}
};
template <class... Ts> int build(Ts... ts) {
    Point point(ts...);
    return point.value;
}
template <class...> struct Rank {
    static constexpr int value = 7;
};
template <class T> struct Tag {
    using type = T;
};
template <class T> using Underlying = typename Tag<Tag<T>>::type;
int main() {
    Underlying<int>::type v = 2;
    return build(3, v) + Rank<int, double>::value;
}
