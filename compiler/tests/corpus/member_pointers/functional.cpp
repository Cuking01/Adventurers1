#include <functional>
#include <type_traits>
struct Point {
    int x, y;
};
static_assert(std::is_member_pointer_v<int Point::*const>);
static_assert(!std::is_member_pointer_v<int Point::*&>);
static_assert(!std::is_member_pointer_v<int*>);
static_assert(std::is_member_object_pointer_v<decltype(&Point::y)>);
static_assert(!std::is_member_function_pointer_v<int Point::*>);
static_assert(!std::is_pointer_v<int Point::*>);
static_assert(std::is_function_v<int(int)>);
static_assert(!std::is_function_v<int (*)(int)>);
int main() {
    Point p{3, 4};
    auto x = std::mem_fn(&Point::x);
    auto member = &Point::y;
    x(p) += std::invoke(member, &p);
    std::invoke(member, std::ref(p)) += 10;
    return x(std::cref(p)) * 10 + std::invoke(&Point::y, p);
}
