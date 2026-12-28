template <class T> using Ref = T&;
template <class T> using Pointer = T*;
template <class... Ts> constexpr int sum(Ts... values) {
    return (0 + ... + values);
}

template <class... Ts> constexpr int total(Ts... values) {
    return sum(static_cast<Ref<Ts>>(values)...);
}

template <class... Ts> int modify(Ts&... values) {
    auto increment = [](auto* ptr) { return ++*ptr; };
    // The source objects are mutable. Exercise nested closing tokens both
    // inside function arguments and around a complete pack expansion.
    return sum(increment(const_cast<Pointer<Ts>>(static_cast<Pointer<const Ts>>(&values)))...);
}
static_assert(total() == 0);
static_assert(total(2, 4, 8) == 14);
int main() {
    int a = 1, b = 3;
    int result = modify(a, b);
    return 10 * total(a, b) + result;
}
