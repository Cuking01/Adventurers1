#include <functional>

int& larger(int& a, int& b) { return a > b ? a : b; }
void spend(int& pool, int amount) { pool -= amount; }

int main() {
    int x = 5, y = 12;
    std::invoke(larger, x, y) += 4;
    std::invoke(&spend, std::ref(x), 2);
    auto consume = std::ref(spend);
    consume(y, 3);
    auto select = std::cref(larger);
    std::invoke(select, x, y) += 2;
    return x * 100 + y;
}
