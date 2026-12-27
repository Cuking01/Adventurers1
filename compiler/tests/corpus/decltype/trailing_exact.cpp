#include <type_traits>
struct Token {
    int count;
};
template <class T> constexpr auto project(T& x) -> decltype(auto) {
    return (x.count);
}
constexpr auto snapshot(Token& x) -> decltype(auto) {
    return x.count;
}
constexpr int run() {
    Token t{4};
    static_assert(std::is_same_v<decltype(project(t)), int&>);
    static_assert(std::is_same_v<decltype(snapshot(t)), int>);
    auto get = [](auto& x) -> decltype(auto) { return (x.count); };
    auto read = [](const auto& x) -> decltype(auto) { return x; };
    const auto& saved = read(t);
    int prior = snapshot(t);
    get(t) += 3;
    project(t) *= 2;
    return saved.count + prior;
}
static_assert(run() == 18);
int main() {
    return run();
}
