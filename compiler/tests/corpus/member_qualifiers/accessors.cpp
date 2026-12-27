#include <type_traits>
#include <utility>

template <class T> struct Box {
    T item;
    constexpr T& value() & { return item; }
    constexpr const T& value() const& { return item; }
    constexpr T&& value() && { return std::move(item); }
    constexpr const T&& value() const&& { return std::move(item); }
};

constexpr int inspect() {
    Box<int> b{4};
    const Box<int> c{5};
    static_assert(std::is_same_v<decltype(b.value()), int&>);
    static_assert(std::is_same_v<decltype(c.value()), const int&>);
    static_assert(std::is_same_v<decltype(Box<int>{}.value()), int&&>);
    static_assert(std::is_same_v<decltype(std::move(c).value()), const int&&>);
    b.value() += 7;
    int&& alias = std::move(b).value();
    alias += 2;
    return b.value() * 100 + c.value() + Box<int>{1}.value();
}

static_assert(inspect() == 1306);
int main() {
    return inspect();
}
