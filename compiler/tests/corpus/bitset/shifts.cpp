#include <bitset>
#include <cstddef>

int main() {
    using Flags = std::bitset<130>;
    std::size_t marked[] = {0, 2, 32, 62, 63, 64, 66, 95, 126, 127, 129};
    std::size_t shifts[] = {0, 1, 31, 63, 64, 65, 127, 128, 129, 130, 131, static_cast<std::size_t>(-1)};
    Flags initial;
    for (auto i : marked)
        initial.set(i);
    int total = 0;
    for (auto n : shifts) {
        Flags left;
        Flags right;
        for (auto i : marked) {
            if (n < initial.size() - i) left.set(i + n);
            if (i >= n) right.set(i - n);
        }
        if ((initial << n) != left || (initial >> n) != right) return -1;
        auto a = initial;
        auto b = initial;
        if ((a <<= n) != left || (b >>= n) != right) return -2;
        total += static_cast<int>(a.count() + b.count());
    }
    return total;
}
