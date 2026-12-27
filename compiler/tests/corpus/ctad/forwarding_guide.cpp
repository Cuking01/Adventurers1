#include <type_traits>
template <class T> struct Token {
    T value;
};
template <class T> Token(T&&) -> Token<T>;
int main() {
    int x = 8;
    Token t{x};
    Token b{2};
    t.value += 5;
    static_assert(std::is_same_v<decltype(t.value), int&>);
    static_assert(std::is_same_v<decltype(b.value), int>);
    return x + b.value;
}
