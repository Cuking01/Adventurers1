#include <initializer_list>
struct One {
    int n;
    constexpr One(int x) : n(x) {}
};
struct Two {
    int n;
    constexpr Two(int a, int b) : n(a + b) {}
};
struct Many {
    int n;
    constexpr Many(std::initializer_list<int> values) : n(int(values.size())) {}
};
struct Default {
    int n;
    constexpr Default(int a, int* p = nullptr) : n(a + (p ? 1 : 0)) {}
};
struct Generic {
    int n;
    template <class T> constexpr Generic(T a, T b) : n(int(a * b)) {}
};

constexpr int ordinary(One) {
    return -1;
}
constexpr int ordinary(Two t) {
    return t.n;
}
constexpr int ordinary(Default t) {
    return t.n * 2;
}
constexpr int direct(One) {
    return -2;
}
constexpr int direct(Generic g) {
    return g.n;
}
constexpr int sequence(One) {
    return -3;
}
constexpr int sequence(Many m) {
    return m.n;
}
constexpr int single(Two) {
    return -4;
}
constexpr int single(Many m) {
    return m.n;
}
constexpr int rows(std::initializer_list<One>) {
    return -5;
}
constexpr int rows(std::initializer_list<Two> values) {
    return values.begin()[0].n + values.begin()[1].n;
}

static_assert(ordinary({2, 3}) == 5 && ordinary({2, nullptr}) == 4);
static_assert(direct({2, 3}) == 6);
static_assert(sequence({}) == 0 && sequence({2, 3, 4}) == 3);
static_assert(single({5}) == 1);
static_assert(rows({{1, 2}, {3, 4}}) == 10);
int main() {
    return ordinary({3, 4}) + ordinary({3, nullptr}) + direct({3, 4}) + sequence({}) + sequence({4, 5, 6}) +
           single({3}) + rows({{2, 3}, {4, 5}});
}
