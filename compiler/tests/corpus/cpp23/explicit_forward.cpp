#include <type_traits>
#include <utility>

struct Box {
    int value;
    template<class Self>
    constexpr decltype(auto) get(this Self&& self) {
        return (static_cast<Self&&>(self).value);
    }
    constexpr int plus(this const auto& self, int n) { return self.value + n; }
};

constexpr int total() {
    Box b{7};
    b.get() += 10;
    return b.plus(3);
}
static_assert(total() == 20);
static_assert(std::is_same_v<decltype(std::declval<Box&>().get()), int&>);
static_assert(std::is_same_v<decltype(std::declval<const Box&>().get()), const int&>);
static_assert(std::is_same_v<decltype(std::declval<Box&&>().get()), int&&>);
int main() {
    const Box b{6};
    Box other{2};
    other.get() = 16;
    return total() + b.get() + std::move(other).get();
}
