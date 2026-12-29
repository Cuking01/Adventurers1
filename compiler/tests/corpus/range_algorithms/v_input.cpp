#include <algorithm>
#include <iterator>
#include <ranges>

struct Input {
    using value_type = int;
    using difference_type = std::ptrdiff_t;
    using iterator_concept = std::input_iterator_tag;
    using pointer = int*;
    using reference = int&;
    int** current;
    int& operator*() const { return **current; }
    Input& operator++() { ++*current; return *this; }
    void operator++(int) { ++*current; }
    bool operator==(int* end) const { return *current == end; }
};
struct Engine {
    using result_type = unsigned;
    unsigned state = 3;
    static constexpr unsigned min() { return 0; }
    static constexpr unsigned max() { return 15; }
    unsigned operator()() { return state = (state + 5u) % 16u; }
};

int main() {
    int values[] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    int* position = values;
    auto one = std::ranges::subrange(Input{&position}, values + 9);
    auto odd = one | std::views::filter([](int x) { return x % 2 != 0; });
    auto part = odd | std::views::take(10);
    static_assert(!std::ranges::forward_range<decltype(odd)>);
    static_assert(!std::ranges::forward_range<decltype(part)>);
    int output[3]{};
    Engine g;
    if (std::ranges::sample(part, output, 3, g) != output + 3) return -1;
    if (position != values + 9) return -2;
    for (int n : output) if (n < 1 || n > 9 || !(n % 2)) return -3;
    if (output[0] == output[1] || output[1] == output[2] || output[0] == output[2]) return -4;
    return 42;
}
