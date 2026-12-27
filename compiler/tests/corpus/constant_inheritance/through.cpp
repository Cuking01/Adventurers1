struct Flag {
    int flag;
};
struct A {
    int n;
};
struct B : Flag, A {
    int value;
};
struct Root {
    int base;
};
struct D : Root, B {
    int extra;
};
constexpr int read(const A& a) {
    const B& b = static_cast<const B&>(a);
    const D& d = static_cast<const D&>(b);
    return a.n + b.value + d.extra;
}
constexpr int run() {
    D data{{11}, {{4}, {6}, 8}, 13};
    return read(data);
}
static_assert(run() == 27);
int main() {
    return run();
}
