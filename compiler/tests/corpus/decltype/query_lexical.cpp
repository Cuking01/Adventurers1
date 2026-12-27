#include <type_traits>
int initial = 9;
constexpr bool scalar = std::is_same_v<decltype(initial), int>;
static_assert(scalar);
int main() {
    int x = 2;
    int& y = x;
    using Alias = decltype(x);
    using Ref = std::remove_reference_t<decltype(y)>;
    constexpr auto direct = std::is_same_v<decltype((x)), int&>;
    static_assert(std::is_same_v<decltype(y), int&> && direct);
    double result = 0;
    {
        double x = 9.5;
        Ref a = 4;
        Alias b = 7;
        result = x + a + b;
        static_assert(std::is_same_v<decltype(b), int>);
    }
    return int(result) + int(direct);
}
