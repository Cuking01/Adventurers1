#include <type_traits>
#include <utility>
#include <vector>

int main() {
    std::vector a{5, 7, 9};
    std::vector b(3, a[1]);
    int input[]{5, 7, 9};
    std::vector iterated(input, input + 3);
    static_assert(std::is_same_v<decltype(iterated), std::vector<int>>);
    if (iterated != a) return -1;
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_containers_ranges)
    std::vector ranged(std::from_range, input);
    static_assert(std::is_same_v<decltype(ranged), std::vector<int>>);
    if (ranged != a) return -2;
#endif
    auto* copy = new decltype(b)(b);
    std::vector<int> c = std::move(*copy);
    delete copy;
    static_assert(std::is_same_v<decltype(a), std::vector<int>>);
    static_assert(std::is_same_v<decltype(b), std::vector<int>>);
    static_assert(std::is_same_v<decltype(c), std::vector<int>>);
    return a[0] + a[1] + a[2] + c[0] + c[1] + c[2];
}
