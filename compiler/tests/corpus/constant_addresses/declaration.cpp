#include <type_traits>
struct Base {
    static int count;
    static const int& item;
};
struct Derived : Base {};
constexpr auto inspect() {
    Derived value{};
    static_assert(std::is_same_v<decltype(value.count), int>);
    static_assert(std::is_same_v<decltype((value.count)), int&>);
    static_assert(std::is_same_v<decltype(Base::item), const int&>);
    static_assert(std::is_same_v<decltype(value.item), const int&>);
    return sizeof(value.count) == sizeof(int) && sizeof(Derived{}.item) == sizeof(int);
}
static_assert(inspect());
int main() {
    return inspect();
}
