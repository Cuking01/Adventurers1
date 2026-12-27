namespace timebox {
template <class T> constexpr int rank(T) {
    return 3;
}
inline namespace v1 {
constexpr int rank(double) {
    return 7;
}
} // namespace v1
} // namespace timebox
constexpr int (*ordinary)(double) = &timebox::rank;
constexpr int (*generic)(double) = &timebox::rank<>;
static_assert(ordinary(1.0) == 7 && generic(1.0) == 3);
static_assert(timebox::rank<>(1.0) == 3);
int main() {
    int (*p)(int) = timebox::rank<int>;
    return ordinary(1.0) * 100 + generic(1.0) * 10 + p(3);
}
