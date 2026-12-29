#include <functional>
#include <initializer_list>
#include <type_traits>
#include <utility>

struct Lvalue {
    int operator()(int n) & { return n + 1; }
};
struct List {
    int n;
    List(std::initializer_list<int> values, int start) : n(start) {
        for (int item : values) n += item;
    }
    List(const List&) = delete;
    List(List&&) = delete;
    int operator()(int k) { return n += k; }
};
int plus1(int n) { return n + 1; }

int main() {
    using Fn = std::function<int(int)>;
    using Job = std::move_only_function<int(int)>;
    static_assert(std::is_constructible_v<Fn, Lvalue>);
    static_assert(!std::is_constructible_v<Job, Lvalue>);
    static_assert(!std::is_assignable_v<Fn&, int>);
    static_assert(!std::is_assignable_v<Job&, int>);
    static_assert(!std::is_constructible_v<Job, std::in_place_type_t<List>, int>);
    Fn forward = Lvalue{};
    Job total(std::in_place_type<List>, {1, 2, 3}, 20);
    int value = forward(5);
    int delta = total(4);
#if defined(__ADV_HAS_FUNCTION_REF) || defined(__cpp_lib_function_ref)
    using Ref = std::function_ref<int(int)>;
    static_assert(!std::is_assignable_v<Ref&, Lvalue>);
    static_assert(std::is_assignable_v<Ref&, Ref>);
    static_assert(std::is_assignable_v<Ref&, int(*)(int)>);
    Ref callback(forward);
    callback = &plus1;
    return value + delta + callback(5);
#else
    return value + delta + plus1(5);
#endif
}
