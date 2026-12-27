constexpr int select(int low) {
    int high = 7;
    int value = 30;
    auto accepted = [=](int value) { return value >= low && value < high; };
    auto update = [&](int step) {
        if (accepted(step)) value += step;
    };
    high = 2;
    update(5);
    update(8);
    return value;
}
static_assert(select(3) == 35);
int main() {
    return select(2);
}
