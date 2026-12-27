#include <array>
#include <span>

template<std::size_t N>
int intervals() {
    std::array<int, N> counts{};
    std::span<int, N> row(counts);
    for (std::size_t i = 0; i <= N; ++i) {
        auto start = row.data();
        if (i) start += i;
        if (row.last(N - i).data() != start) return -1;
        if (row.first(i).size() != i || row.subspan(i).data() != start) return -2;
        for (std::size_t n = 0; n <= N - i; ++n) {
            auto range = row.subspan(i, n);
            if (range.size() != n || range.data() != start) return -3;
            for (int& count : range) ++count;
        }
    }
    int total = 0;
    for (std::size_t i = 0; i < N; ++i) {
        if (counts[i] != int((i + 1) * (N - i))) return -4;
        total += counts[i];
    }
    return total;
}

int main() {
    return intervals<0>() + intervals<1>() + intervals<2>() + intervals<5>() + intervals<8>();
}
