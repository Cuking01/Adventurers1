template <class T> struct Cost;
template <> struct Cost<char> {
    using type = int;
};
template <class T> constexpr typename Cost<T>::type cost(T) {
    return 2;
}
constexpr int cost(double) {
    return 5;
}

template <class T> struct PendingResult {
    static_assert(T::unknown);
};
template <class T> PendingResult<T> pick(T) {
    return {};
}
int pick(int n) {
    return n;
}

static_assert(cost(1) == 5);
static_assert(cost('A') == 2);
int main() {
    // The unselected return type and function body need no definition.
    return pick(6) + 10 * cost(3) + cost('B');
}
