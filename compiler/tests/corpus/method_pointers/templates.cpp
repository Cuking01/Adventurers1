#include <type_traits>
struct Parent {
    int value = 5;
    template <class T> T plus(T item) const { return value + item; }
    int run(int x) const { return x + value; }
};
struct Child : Parent {
    using Parent::plus;
    using Parent::run;
    int run(int x, int y) const { return x * y; }
};
template <class T> struct Box {
    T data;
    auto scale(T n) const { return n * data; }
};
int main() {
    auto a = &Parent::plus<int>;
    double (Child::*b)(double) const = &Child::plus;
    int (Parent::*c)(int) const = &Child::run;
    int (Child::*d)(int, int) const = &Child::run;
    auto e = &Box<int>::scale;
    static_assert(std::is_same_v<decltype(a), int (Parent::*)(int) const>);
    Child x;
    return (x.*a)(1) + int((x.*b)(3.25)) + (x.*c)(6) + (x.*d)(3, 9) + (Box<int>{7}.*e)(3);
}
