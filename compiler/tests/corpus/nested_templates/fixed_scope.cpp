namespace traits {
template <class Kind> class Scale {
    using Value = Kind;
    static constexpr int base = 3;

  public:
    template <class T> struct Apply;
};
} // namespace traits
template <> template <> struct traits::Scale<int>::Apply<double> {
    Value n;
    constexpr int read() const { return base * n; }
};
constexpr traits::Scale<int>::Apply<double> power{7};
static_assert(power.read() == 21);
int main() {
    return power.read();
}
