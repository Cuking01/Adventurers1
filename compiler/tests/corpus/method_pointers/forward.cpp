#include <functional>
#include <tuple>
#include <type_traits>
struct A {
    int n = 5;
    int add(int x) { return n += x; }
    int mul(int x) const { return n * x; }
};
static_assert(std::is_member_function_pointer_v<decltype(&A::mul)>);
static_assert(!std::is_member_object_pointer_v<decltype(&A::mul)>);
static_assert(std::is_member_pointer_v<decltype(&A::add)>);
int main() {
    A a;
    auto x = std::mem_fn(&A::add);
    x(std::ref(a), 5);
    std::invoke(&A::add, &a, 3);
    auto f = &A::mul;
    auto args = std::make_tuple(std::cref(a), 3);
    return std::invoke(f, std::cref(a), 2) + std::apply(f, args);
}
