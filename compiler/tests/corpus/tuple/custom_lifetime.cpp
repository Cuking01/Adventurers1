#include <tuple>
int live = 0, order = 0;
struct Score {
    int n;
    Score(int i) : n(i) {
        ++live;
        order = order * 10 + n;
    }
    Score(const Score&) = delete;
    Score(Score&&) = delete;
    ~Score() {
        --live;
        order = order * 10 + n;
    }
};
struct Offer {
    template <std::size_t I> Score get() && { return Score(I + 1); }
};
namespace std {
template <> struct tuple_size<Offer> : integral_constant<size_t, 2> {};
template <size_t I> struct tuple_element<I, Offer> {
    using type = Score;
};
} // namespace std
int main() {
    {
        auto [first, second] = Offer{};
        if (live != 2 || order != 12) return -1;
        if (first.n * 10 + second.n != 12) return -2;
    }
    return order + live;
}
