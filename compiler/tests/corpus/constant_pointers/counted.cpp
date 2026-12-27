#include <algorithm>
#include <array>

struct Action {
    int score, cost;
};
struct Less {
    constexpr bool operator()(const Action& a, const Action& b) const { return a.score < b.score; }
};
constexpr std::array<Action, 3> plans{{{2, 3}, {4, 7}, {3, 6}}};

constexpr int best() {
    auto choice = std::max_element(plans.begin(), plans.end(), Less{});
    return (choice - plans.data()) * 10 + choice->cost;
}
static_assert(best() == 17);
static_assert(&plans.front() == plans.begin());
int main() {
    return best();
}
