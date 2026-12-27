#include <type_traits>
struct X {
    int a;
};
struct Y {
    int b;
};
struct D : X, Y {
    int c;
};
static_assert(std::is_same_v<decltype(&D::b), int Y::*>);
int D::*pick(int k) {
    return k == 0 ? &D::c : k == 1 ? &Y::b : nullptr;
}
int main() {
    D d{{11}, {7}, 5};
    int Y::*p = &Y::b;
    int D::*q = p;
    int total = 0;
    for (int i = 0; i < 3; ++i) {
        auto member = pick(i);
        if (member) total += d.*member;
        if (p == member) total *= 2;
    }
    d.*q -= 3;
    int Y::*back = static_cast<int Y::*>(&D::c);
    return total + (&d)->*p + d.*back + (q == &D::b);
}
