#include <algorithm>
#include <array>
#include <iterator>
#include <memory>
#include <ranges>

struct Record {
    int slot;
    int hp;
    constexpr Record* operator&() { return nullptr; }
};

constexpr int check() {
    std::array<Record, 3> rows{{{1, 3}, {2, 5}, {3, 5}}};
    auto it = std::ranges::find(rows.rbegin(), rows.rend(), 5, &Record::hp);
    if (it == rows.rend()) return -1;
    auto pos = std::ranges::max_element(rows.rbegin(), rows.rend(), {}, &Record::hp);
    if (it != pos || (*it).slot != 3) return -2;
    (*++it).hp = 7;
    return 10 * rows[1].hp + (*it).slot;
}
static_assert(check() == 72);

int main() {
    Record data[] = {{3, 10}, {5, 50}};
    auto it = std::rbegin(data);
    if (it.operator->() != std::addressof(data[1])) return -1;
    it->hp -= 5;
    auto tail = it++;
    return check() * 100 + tail->hp + it->slot;
}
