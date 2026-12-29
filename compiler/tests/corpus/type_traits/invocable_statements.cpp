#include <type_traits>
#include <utility>

int calls;
auto choose(int n) {
    ++calls;
    if (n < 0) return -n;
    auto result = n + 2;
    return result;
}
int main() {
    int seen = 0;
    auto increment = [&](int v) { ++seen; return v; };
    auto select = [](int& v) -> decltype(auto) {
        int& ref = v;
        ++ref;
        if (ref > 3) return (ref);
        return (v);
    };
    auto map = [offset = 2](auto x) {
        auto result = x + offset;
        if constexpr (std::is_same_v<decltype(x), double>) return result;
        else return result + 4;
    };
    auto act = [&] { ++seen; };
    static_assert(std::is_same_v<std::invoke_result_t<decltype(increment)&, int&>, int>);
    static_assert(std::is_same_v<std::invoke_result_t<decltype(select), int&>, int&>);
    static_assert(std::is_same_v<std::invoke_result_t<decltype(map), int>, int>);
    static_assert(std::is_same_v<std::invoke_result_t<decltype(map), double>, double>);
    static_assert(std::is_same_v<std::invoke_result_t<decltype(act)>, void>);
    static_assert(std::is_same_v<decltype(choose(1)), int>);
    if (calls || seen) return 1;
    int n = 4;
    int first = increment(n);
    select(n) += 3;
    act();
    int second = choose(n);
    return first + map(n) + seen + second + calls;
}
