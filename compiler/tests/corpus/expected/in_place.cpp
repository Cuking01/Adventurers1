#include "native_noexcept.hpp"
#include <expected>

struct Detail {
    int cost;
    Detail(int& counter, int base, int scale, int bonus) NATIVE_NOEXCEPT : cost(base * scale + bonus) {
        ++counter;
    }
    Detail(const Detail&) = delete;
    Detail(Detail&&) = delete;
};

int main() {
    int count = 0;
    std::expected<Detail, Detail> item(std::unexpect, count, 3, 4, 5);
    if (item || count != 1 || item.error().cost != 17) return -1;
    item.emplace(count, 5, 6, 7);
    if (!item || count != 2 || item->cost != 37) return -2;
    std::expected<void, Detail> result(std::unexpect, count, 1, 2, 3);
    if (result || result.error().cost != 5) return -3;
    result.emplace();
    if (!result) return -4;
    return count * 100 + item->cost;
}
