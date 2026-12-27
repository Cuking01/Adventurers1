#include <functional>
#include <tuple>

struct Bonus {
    int n;
    explicit Bonus(int value) : n(value) {}
    Bonus(Bonus& source) : n(source.n + 1) {}
    Bonus(const Bonus& source) : n(source.n + 2) {}
    Bonus(Bonus&& source) : n(source.n) {}
};

int main() {
    int score = 0;
    auto base = std::make_tuple(std::ref(score), Bonus(5));
    // Copying the tuple must use the const copy of its value element
    // and preserve the binding of the reference element.
    auto other = base;
    std::get<0>(other) += std::get<1>(other).n;
    return score * 10 + std::get<1>(base).n;
}
