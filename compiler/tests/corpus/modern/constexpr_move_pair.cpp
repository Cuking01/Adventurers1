#include <utility>
struct Cost {
    int value;
};
constexpr int run() {
    auto entry = std::make_pair(Cost{3}, 5);
    auto copy = std::move(entry);
    copy.first.value += 2;
    return 10 * entry.first.value + copy.first.value + copy.second;
}
static_assert(run() == 40);
int main() {
    return run();
}
