struct Attack {
    template <class T> struct Scale {
        static constexpr int adjust(T value) { return int(value); }
    };
};
template <> struct Attack::Scale<int>;
using Flat = Attack::Scale<int>;
Flat* cached;
template <> struct Attack::Scale<int> {
    static constexpr int adjust(int n) { return 2 * n; }
};
static_assert(Flat::adjust(9) == 18);
int main() {
    Flat flat;
    cached = &flat;
    return cached->adjust(5) + Attack::Scale<double>::adjust(3.5);
}
