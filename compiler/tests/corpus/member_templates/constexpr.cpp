struct Product {
    int score;
    template<class T> constexpr Product(T x, int factor = 2) : score(int(x) * factor) {}
    template<class T> constexpr int add(T bonus) const { return score + int(bonus); }
    template<int K> constexpr int scale() const { return K * score; }
};
constexpr Product fixed(4.0);
static_assert(fixed.add(3) == 11);
static_assert(fixed.scale<3>() == 24);
int main() {
    Product p(7, 2);
    return p.add(0.5) + fixed.scale<2>();
}
