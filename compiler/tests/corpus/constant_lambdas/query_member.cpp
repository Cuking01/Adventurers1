template <class T> struct Trait {
    static constexpr int weight = 1;
};
template <> struct Trait<int> {
    static constexpr int weight = 3;
};
constexpr int run(int n) {
    auto mass = [=] {
        auto weight = n + 2;
        return Trait<decltype(weight)>::weight * weight;
    };
    return mass();
}
static_assert(run(6) == 24);
int main() {
    return run(5);
}
