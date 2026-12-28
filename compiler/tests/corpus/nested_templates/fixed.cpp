template <class Kind> struct Rating {
    template <class Field> struct Rule {
        int factor = 2;
        int apply(int v) const { return factor * v; }
    };
};
template <> template <> struct Rating<int>::Rule<double> {
    constexpr int apply(int v) const { return v + 5; }
};

static_assert(Rating<int>::Rule<double>{}.apply(6) == 11);
int main() {
    return Rating<int>::Rule<double>{}.apply(1) * 100 + Rating<int>::Rule<int>{}.apply(2) * 10 +
           Rating<double>::Rule<double>{}.apply(4);
}
