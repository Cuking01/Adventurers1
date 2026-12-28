#include <concepts>
template <class T> struct Table {
    int base;
    int add(int n)
        requires(!std::integral<T>)
    {
        return base + n;
    }
    int add(int n)
        requires std::integral<T>
    {
        return base + 3 * n;
    }
    static int constant()
        requires(!std::integral<T>)
    {
        return 2;
    }
    static int constant()
        requires std::integral<T>
    {
        return 4;
    }
};
int main() {
    using S = Table<int>;
    using D = Table<double>;
    int (S::*f)(int) = &S::add;
    int (D::*g)(int) = &D::add;
    int (*s)() = &S::constant;
    int (*d)() = &D::constant;
    S x{5};
    D y{3};
    return (x.*f)(2) + (y.*g)(4) + s() * 4 + d();
}
