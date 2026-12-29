#include <initializer_list>

struct Pair { int x, y; };

int main() {
    auto add = [](Pair p) {
        auto [x, y] = p;
        return x + y;
    };
    auto sum = [bias = 3](std::initializer_list<int> values) {
        int total = bias;
        for (auto x : values) total += x;
        return total;
    };
    auto first = [](const Pair& a, auto other) { return a.x + other; };
    return add({2, 5}) + sum({4, 6, 8}) + first({9, 0}, 5);
}
