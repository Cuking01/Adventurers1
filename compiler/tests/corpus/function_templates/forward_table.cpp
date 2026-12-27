template <class T> constexpr T advance(T, T step = T(2));

constexpr int (*jump)(int, int) = &advance<int>;
constexpr auto indirect = &advance<long>;

template <class U> constexpr U advance(U current, U count) {
    return current + count;
}

static_assert(&advance<int> == jump);

int main() {
    return jump(4, 9) * 10 + advance(4) + int(indirect(11, -1));
}
