struct A {
    int a;
};
struct B {
    int b;
    constexpr int times(int x) const { return b * x; }
};
struct D : A, B {
    constexpr int total(int x) const { return a + b + x; }
};
using F = int (D::*)(int) const;
using G = int (B::*)(int) const;
constexpr F first = &B::times;
constexpr G second = static_cast<G>(&D::total);
constexpr D item{{3}, {5}};
static_assert((item.*first)(3) == 15);
static_assert((item.*second)(3) == 11);
static_assert(first == &B::times);
int main() {
    return (item.*first)(4) + (item.*second)(3);
}
