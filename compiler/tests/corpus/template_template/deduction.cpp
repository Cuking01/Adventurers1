template <class T> struct First {
    T n;
};
template <class T> struct Second {
    T n;
};

template <template <class> class Box, class T> constexpr T total(const Box<T>& a, const Box<T>& b) {
    return a.n + b.n;
}
template <template <class> class Box, class T> constexpr Box<T> scaled(T n) {
    return Box<T>{n * 2};
}

static_assert(total(First<int>{4}, First<int>{5}) == 9);
int main() {
    auto later = scaled<Second>(6);
    return total(later, Second<int>{2}) + scaled<First>(3).n;
}
