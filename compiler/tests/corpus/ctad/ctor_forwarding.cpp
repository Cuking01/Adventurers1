#include <type_traits>
template<class T>
struct Entry {
    T key;
    bool byRef;
    template<class U> constexpr Entry(T key, U&& value)
        : key(key), byRef(std::is_lvalue_reference_v<U>) {}
};
template<class T>
struct Callback {
    T tag;
    unsigned count;
    template<class... A> constexpr Callback(T key, A&&... args)
        : tag(key), count(sizeof...(args)) {}
};
int main() {
    int x = 19;
    Entry first(3, x);
    Entry second(8, 9);
    Callback call(4, first, second, 7);
    static_assert(std::is_same_v<decltype(first), Entry<int>>);
    static_assert(std::is_same_v<decltype(second), Entry<int>>);
    static_assert(std::is_same_v<decltype(call), Callback<int>>);
    return first.byRef * 10 + second.byRef + call.count;
}
