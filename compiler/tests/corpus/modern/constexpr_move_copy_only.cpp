#include <utility>
struct Budget {
    int points;
    constexpr Budget(int n) : points(n) {}
    constexpr Budget(const Budget&) = default;
    constexpr Budget& operator=(const Budget&) = default;
};
constexpr int run() {
    Budget draft{4};
    Budget selected = std::move(draft);
    draft.points += 2;
    Budget final{1};
    final = std::move(selected);
    return draft.points * 10 + final.points;
}
static_assert(run() == 64);
int main() {
    return run();
}
