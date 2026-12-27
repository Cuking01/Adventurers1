#include <type_traits>
template <class T> int points = 5;
int calls = 0;
int read() {
    ++calls;
    return 4;
}
int main() {
    auto v = read();
    using A = decltype(v);
    points<decltype(read())> = 7;
    points<decltype(v)> += points<A>;
    static_assert(std::is_same_v<decltype(read()), int>);
    return 100 * calls + points<int> + points<double>;
}
