template <typename T> struct Cell {
    T value;
    template <class U> constexpr Cell added(U amount) const { return Cell{value + amount}; }
};

template <typename T> constexpr T twice(T item) {
    item.value *= 2;
    return item;
}
constexpr auto seed = Cell<int>{7};
constexpr auto result = twice(seed.added(3));
static_assert(result.value == 20 && seed.value == 7);
int main() {
    auto value = twice(seed);
    return value.added(2).value * 10 + result.value;
}
