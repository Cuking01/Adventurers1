struct A {
    constexpr int operator-(double) const { return 1; }
};
struct B : private A {};
constexpr int operator-(const B&, int) {
    return 3;
}
constexpr int f() {
    return B{} - 1;
}
static_assert(f() == 3);
int main() {
    return f();
}
