#include <tuple>
#include <type_traits>

int square(int value) { return value * value; }

int main() {
    const int n = 4;
    char name[] = "ice";
    auto params = std::make_tuple(square, n, name);
    static_assert(std::is_same_v<decltype(params), std::tuple<decltype(&square), int, char*>>);
    static_assert(std::is_same_v<std::decay_t<decltype("ice")>, const char*>);
    std::get<2>(params)[0] = 'a';
    return std::get<0>(params)(std::get<1>(params)) + name[0];
}
