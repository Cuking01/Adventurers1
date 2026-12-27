#include <type_traits>
struct Foo {
    int x;
    int t() { return std::is_same_v<decltype(this), Foo*>; }
};
int main() {
    Foo f{};
    return f.t();
}
