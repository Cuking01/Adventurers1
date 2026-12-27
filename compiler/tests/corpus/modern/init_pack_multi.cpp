template <class... T> constexpr int build(T... x) {
    auto f = [... squared = x * x, ... doubled = (2 * x)]<class U>(U bonus) {
        return (bonus + ... + (squared + doubled));
    };
    return f(4);
}
static_assert(build(1, 2, 3) == 30);
int main() {
    return build(4, 5) + build();
}
