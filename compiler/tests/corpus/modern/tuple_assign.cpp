#include <tuple>
#include <utility>

constexpr int applyCosts() {
    int a = 1, b = 2;
    auto refs = std::tie(a, b);
    auto costs = std::make_tuple(7, 9);
    refs = costs;
    if (a != 7 || b != 9) return -1;
    std::tie(b, a) = std::pair{3, 8};
    if (a != 8 || b != 3) return -2;
    std::pair<int&, int&> linked{a, b};
    (linked = std::pair{5, 6}).second += 1;
    if (a != 5 || b != 7) return -3;
    std::pair<int, int> values{1, 2};
    values = linked;
    std::pair<int, int> copy{0, 0};
    copy = values;
    std::tie(a, std::ignore) = copy;
    return a * 10 + copy.second;
}
static_assert(applyCosts() == 57);
int main() {
    return applyCosts();
}
