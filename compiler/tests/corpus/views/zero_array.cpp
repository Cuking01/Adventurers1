#include <array>
#include <iterator>
#include <span>

struct Action {
    Action() = delete;
    explicit Action(int code) : value(code) {}
    int value;
};

int main() {
    std::array<Action, 0> actions{};
    if (!actions.empty() || actions.begin() != actions.end()) return -1;
    if (actions.max_size() != 0 || std::size(actions) != 0) return -2;
    std::span<const Action> view(actions.data(), actions.size());
    std::array<int, 0> a{}, b{};
    a.fill(7);
    a.swap(b);
    return view.empty() && std::empty(a) && std::cbegin(b) == std::cend(b);
}
