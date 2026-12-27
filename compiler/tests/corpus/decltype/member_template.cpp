#include <type_traits>
template <class T> struct R {
    static constexpr int i = 1;
    T v;
};
template <> struct R<int> {
    static constexpr int i = 7;
    int v;
};
template <class T> int read(T x) {
    return int(2 * x);
}
int main() {
    int x = 6;
    R<decltype(x)> t{x};
    R<decltype(x + 1.)> f{4.25};
    static_assert(R<decltype(x)>::i == 7);
    static_assert(std::is_same_v<decltype(t), R<int>>);
    return read<decltype(x)>(x) + t.v + int(f.v);
}
