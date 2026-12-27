#include <initializer_list>

int score(int x) { return x; }

int score(std::initializer_list<int> values) {
    return 5 + static_cast<int>(values.size());
}

int main() {
    return score(3) * 1000 + score({3}) * 100 + score({2, 4}) * 10 + score({});
}
