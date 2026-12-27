#include <variant>

struct Hit {
    int slot;
    int power;
};
struct Guard {
    int slot;
};

struct Score {
    int operator()(const Hit& h) const { return h.power * 2; }
    int operator()(const Guard& g) const { return g.slot; }
    int operator()(std::monostate) const { return 0; }
};

int main() {
    using V = std::variant<Hit, Guard, std::monostate>;
    V action = Hit{2, 12};
    const V& view = action;
    int score = std::visit(Score{}, view);
    action = Guard{4};
    score += std::visit(Score{}, view);
    action = std::monostate{};
    score += std::visit(Score{}, view);
    std::variant<int, double> weight = 5;
    int calls = 0;
    auto accumulate = [&](auto x) {
        ++calls;
        score += static_cast<int>(x);
    };
    std::visit(accumulate, weight);
    weight = 7.5;
    std::visit(accumulate, weight);
    return score * 10 + calls;
}
