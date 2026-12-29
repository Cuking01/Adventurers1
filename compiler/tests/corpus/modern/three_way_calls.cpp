#include <compare>
int comparisons;
struct Penalty {
    int amount;
    auto operator<=>(const Penalty& other) const {
        ++comparisons;
        return amount <=> other.amount;
    }
    bool operator==(const Penalty& other) const {
        ++comparisons;
        return amount == other.amount;
    }
};
struct Plan {
    int priority;
    Penalty penalty;
    auto operator<=>(const Plan&) const = default;
};
int main() {
    Plan x{1, {7}}, y{2, {3}};
    if (x == y || x >= y || comparisons) return 1;
    y.priority = x.priority;
    if (x <= y || comparisons != 1) return 2;
    if (x == y || comparisons != 2) return 3;
    return 40 + comparisons;
}
