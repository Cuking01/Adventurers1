struct A {
    int n;
};
struct Left : A {
    int value;
};
struct Right : A {
    int value;
};
struct D : Left, Right {
    int weight;
};
constexpr int run() {
    D d{{{1}, 3}, {{2}, 5}, 7};
    Right& r = d;
    A& a = r;
    Right& back = static_cast<Right&>(a);
    D& full = static_cast<D&>(back);
    return back.value + full.weight;
}
static_assert(run() == 12);
int main() {
    return run();
}
