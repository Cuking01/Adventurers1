template <class... T> constexpr auto weighted(int bias, T... scores) {
    return [bias, ... products = (scores * 2)](int n) {
        return sizeof...(products) * n + (bias + ... + products);
    };
}
static_assert(weighted(3, 1, 2, 3)(5) == 30);
static_assert(weighted(8)(3) == 8);
int main() {
    return weighted(10, 1, 2, 3)(7) + weighted(7)(11);
}
