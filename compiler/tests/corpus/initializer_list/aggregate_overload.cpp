#include <initializer_list>

struct Pair {
    int a, b;
};
struct Triple {
    int a, b, c;
};
struct Single {
    int a;
};
struct Pointer {
    int a;
    int* p;
};
struct Ref {
    int a, b;
    int& r;
};
struct Array {
    int a[2];
    int b;
};
struct Base : Pair {
    int c;
};
struct Required {
    int value;
    constexpr Required(int x) : value(x) {}
};
struct Extra {
    int a, b;
    Required n;
};

constexpr int count(Pair) {
    return -1;
}
constexpr int count(Triple n) {
    return n.c;
}
constexpr int array(Pair) {
    return -2;
}
constexpr int array(Array n) {
    return n.a[0] + n.a[1] + n.b;
}
constexpr int nested(Triple) {
    return -3;
}
constexpr int nested(Array n) {
    return n.b;
}
constexpr int base(Pair) {
    return -4;
}
constexpr int base(Base n) {
    return n.b + n.c;
}
constexpr int missing(Extra) {
    return -5;
}
constexpr int missing(Pointer) {
    return -6;
}
constexpr int missing(Ref) {
    return -7;
}
constexpr int missing(Pair n) {
    return n.a + n.b;
}
constexpr int empty(Ref) {
    return -8;
}
constexpr int empty(Triple n) {
    return n.a + n.b + n.c;
}
constexpr int rows(std::initializer_list<Single>) {
    return -9;
}
constexpr int rows(std::initializer_list<Pointer>) {
    return -10;
}
constexpr int rows(std::initializer_list<Pair> list) {
    int sum = 0;
    for (auto n : list)
        sum += n.a + n.b;
    return sum;
}

static_assert(count({1, 2, 3}) == 3);
static_assert(array({1, 2, 3}) == 6);
static_assert(nested({{1, 2}, 3}) == 3);
static_assert(base({{1, 2}, 3}) == 5);
static_assert(missing({1, 2}) == 3);
static_assert(empty({}) == 0);
static_assert(rows({{2, 3}, {4, 5}}) == 14);
int main() {
    return count({2, 3, 4}) + array({2, 3, 4}) + nested({{2, 3}, 4}) + base({{2, 3}, 4}) + missing({2, 3}) +
           empty({}) + rows({{1, 2}, {3, 4}});
}
