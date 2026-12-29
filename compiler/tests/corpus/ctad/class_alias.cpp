#include <type_traits>

template<class T>
class Stack {
    using Size = unsigned;
    using Value = T;
    using Element = Value;
    Size count;
    T item;
public:
    constexpr Stack(Size n, const Element& x) : count(n), item(x) {}
    constexpr int total() const { return count * item; }
};

struct Weight {
    using unit = int;
    int n;
};
template<class T>
struct Scale {
    using Ratio = typename T::unit;
    T item;
    Ratio count;
    constexpr Scale(Ratio n, T value) : item(value), count(n) {}
};

int main() {
    Stack items(5u, 6);
    Scale factor(3, Weight{4});
    static_assert(std::is_same_v<decltype(items), Stack<int>>);
    static_assert(std::is_same_v<decltype(factor), Scale<Weight>>);
    return items.total() + factor.count * factor.item.n;
}
