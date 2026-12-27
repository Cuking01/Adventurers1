#include <tuple>
#include <utility>

struct Step {
    int amount;
    Step(int& pool, int&& count) : amount(count) {
        pool -= count;
        count = 0;
    }
};

int main() {
    int mana = 21, cost = 5;
    auto refs = std::forward_as_tuple(mana, std::move(cost));
    auto spent = std::make_from_tuple<Step>(std::move(refs));
    return spent.amount * 100 + mana + cost;
}
