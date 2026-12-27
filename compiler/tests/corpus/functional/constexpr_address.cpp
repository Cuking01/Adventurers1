#include <memory>

struct Item {
    int n;
    constexpr const Item* operator&() const { return nullptr; }
};

constexpr Item fixed{7};
static_assert(std::addressof(fixed)->n == 7);

constexpr int measured() {
    int amount = 4;
    int* p = std::addressof(amount);
    *p += 3;
    return amount;
}
static_assert(measured() == 7);

int main() {
    return measured() + std::addressof(fixed)->n;
}
