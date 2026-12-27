[[nodiscard("use the result")]] constexpr auto choose(auto x, [[maybe_unused]] int mode) {
    return x + 2;
}
template <class T> [[nodiscard("validate the rank")]] T rank(T n) { return n * 2; }
int main() {
    (void)choose(2, 3);
    return rank(choose(5, 2));
}
