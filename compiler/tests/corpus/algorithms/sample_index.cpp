#include <algorithm>
#include <cstdint>

// Check the implementation's digit arithmetic independently of any
// unspecified mapping a host standard library may use.
#ifdef __ADV_SAMPLE_ALGORITHMS
using Word = std::uint64_t;
constexpr Word maxword = ~Word{0};
template<Word Low, Word High>
struct Digits {
    using result_type = Word;
    Word first;
    Word second;
    int calls = 0;
    static constexpr Word min() { return Low; }
    static constexpr Word max() { return High; }
    Word operator()() {
        ++calls;
        return (calls == 1 ? first : calls == 2 ? second : 0) + Low;
    }
    Word draw(Word n) { return std::__adv_uniform_index<Digits>::get(*this, n); }
};
struct Coin {
    int calls = 0;
    static constexpr Word min() { return maxword - 1; }
    static constexpr Word max() { return maxword; }
    Word operator()() { return ++calls <= 64 ? max() : min(); }
};
#endif

int main() {
#ifdef __ADV_SAMPLE_ALGORITHMS
    Digits<0, maxword> full{maxword, 4};
    if (full.draw(1) || full.calls) return -1;
    if (full.draw(6) != 4 || full.calls != 2) return -2;
    Digits<maxword - 4, maxword> narrow{3, 0};
    if (narrow.draw(3) || narrow.calls != 2) return -3;
    int mask = 0;
    for (int a = 0; a < 3; ++a) {
        for (int b = 0; b < 3; ++b) {
            Digits<11, 13> g{static_cast<Word>(a), static_cast<Word>(b)};
            int index = static_cast<int>(g.draw(7));
            if (a * 3 + b < 7) {
                if (g.calls != 2 || index != a * 3 + b) return -4;
                mask |= 1 << index;
            } else if (g.calls != 4 || index != 0) return -5;
        }
    }
    if (mask != 127) return -6;
    Coin small;
    if (std::__adv_uniform_index<Coin>::get(small, maxword) != 0 || small.calls != 128) return -7;
    Digits<0, maxword / 2> big{1, 0};
    if (big.draw(maxword / 2 + 2) != maxword / 2 + 1 || big.calls != 2) return -8;
#endif
    return 42;
}
