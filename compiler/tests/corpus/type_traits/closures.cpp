#include <type_traits>
struct Base {
    virtual int f() = 0;
};
using Without = Base;
class Secret {
    int x;
};
static_assert(std::is_abstract_v<Without>);
static_assert(!std::is_aggregate_v<Secret>);
template <class T> struct Box {
    T value;
};
static_assert(std::is_aggregate_v<Box<int>>);
int main() {
    auto test = [](int a) { return a; };
    int b = 3;
    auto capt = [b](int a) { return b * a; };
    static_assert(std::is_class_v<decltype(test)> && std::is_empty_v<decltype(test)>);
    static_assert(!std::is_aggregate_v<decltype(test)>);
    static_assert(!std::is_empty_v<decltype(capt)>);
    return test(capt(b));
}
