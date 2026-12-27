#include <functional>

constexpr int update() {
    int value = 9;
    auto add = std::bind_front(
        [](int& n, int step) {
            n += step;
            return n;
        },
        std::ref(value));
    int result = add(5);
    return result + value;
}
static_assert(update() == 28);
int score(const int* values, int index) {
    return 2 * values[index];
}

int main() {
    int values[] = {1, 4};
    auto select = std::bind_front(std::ref(score), values);
    values[1] = 9;
    return update() + select(1);
}
