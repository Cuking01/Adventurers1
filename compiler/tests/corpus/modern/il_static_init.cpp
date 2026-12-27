#include <initializer_list>

using Row = std::initializer_list<int>;
constexpr Row defaults{3, 4};
constinit Row active = defaults;
constinit auto alternate = {8, 9, 10};
constinit Row empty{};
int choose(bool reset) {
    static constinit Row unavailable = {11, 13};
    if (reset) active = defaults;
    if (!active.size()) return unavailable.begin()[1];
    return *active.begin();
}
int main() {
    if (active.begin() != defaults.begin() || empty.size()) return -1;
    auto a = choose(false);
    active = alternate;
    auto b = choose(false);
    active = empty;
    auto c = choose(false);
    return a * 10000 + b * 1000 + c * 10 + choose(true);
}
