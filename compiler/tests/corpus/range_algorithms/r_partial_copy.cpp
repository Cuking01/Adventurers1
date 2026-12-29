#include <algorithm>
#include <type_traits>
#include <vector>
struct In { int score; };
struct Out {
    int rank;
    Out& operator=(const In& src) { rank = src.score; return *this; }
};
struct Stop {
    In* end;
    bool operator==(In* it) const { return it == end; }
    bool operator!=(In* it) const { return it != end; }
};
bool operator==(In* it, Stop s) { return s == it; }
bool operator!=(In* it, Stop s) { return s != it; }
int main() {
    In src[] = {{8}, {2}, {9}, {1}, {5}};
    Out dst[3]{};
    auto comp = std::ranges::less{};
    auto result = std::ranges::partial_sort_copy(src, Stop{src + 5}, dst, dst + 3, comp, &In::score, &Out::rank);
    if (result.in != src + 5 || result.out != dst + 3) return -1;
    if (dst[0].rank != 1 || dst[1].rank != 2 || dst[2].rank != 5) return -2;
    auto empty = std::ranges::partial_sort_copy(src, Stop{src + 5}, dst, dst, comp, &In::score, &Out::rank);
    if (empty.in != src + 5 || empty.out != dst || dst[0].rank != 1) return -3;
    int dest[] = {4, 5};
    auto r = std::ranges::partial_sort_copy(std::vector<int>{42}, dest);
    static_assert(std::is_same_v<decltype(r.in), std::ranges::dangling>);
    auto temp = std::ranges::partial_sort_copy(dest, std::vector<int>(1));
    static_assert(std::is_same_v<decltype(temp.out), std::ranges::dangling>);
    if (r.out != dest + 1 || temp.in != dest + 2 || dest[1] != 5) return -4;
    return dest[0];
}
