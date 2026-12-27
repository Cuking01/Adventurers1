#include <tuple>
#include <utility>
constexpr int run(int n) {
    auto entry = std::make_tuple(n, std::make_pair(3, 6));
    auto& [rank, skill] = entry;
    auto& [base, cost] = skill;
    base += rank;
    cost -= 1;
    auto copy = std::get<1>(entry);
    return copy.first * 10 + copy.second;
}
static_assert(run(2) == 55);
int main() {
    return run(3);
}
