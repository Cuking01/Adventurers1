int main() {
    int points = 4, bonus = 5;
    auto outer = [&, bonus]() {
        auto middle = [&points, bonus](int n) {
            auto apply = [=, &points]() { return points += n * bonus; };
            return apply();
        };
        return middle(2);
    };
    bonus = 20;
    int value = outer();
    return value * 10 + points;
}
