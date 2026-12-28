struct Regular {
    operator int() const { return 3; }
};
struct Derived : Regular {
    template <class T> operator T() const { return T(6); }
};
struct Parent {
    template <class T> operator T() { return T(7); }
};
struct Child : Parent {
    operator int() const { return 2; }
};
struct Handle {
    int* value;
    template <class T> operator T() const { return T::should_not_instantiate(); }
    template <class T> operator T*() const { return value; }
};
int main() {
    int a = Derived{};
    double d = Derived{};
    int b = Child{};
    int* p = Handle{&b};
    return 100 * a + int(10 * d) + *p;
}
