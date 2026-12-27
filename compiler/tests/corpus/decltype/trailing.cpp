template<class Base, class Bonus>
auto total(Base base, Bonus bonus) -> decltype(base + bonus) {
    return base + bonus;
}

int main() {
    int cost = total(4, 3);
    double weight = total(5, 1.25);
    double score = total(1.5, 3);
    return cost * 100 + static_cast<int>(4 * weight + 2 * score);
}
