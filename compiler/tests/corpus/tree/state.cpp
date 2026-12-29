#include <map>
#include <utility>

struct Order {
    bool descending;
    bool operator()(int a, int b) const { return descending ? b < a : a < b; }
};
using Table = std::map<int, int, Order>;

int main() {
    Table down(Order{true});
    Table up(Order{false});
    down[2] = 20;
    down[4] = 40;
    down[3] = 30;
    up[8] = 80;
    up[6] = 60;
    auto old = down.find(3);
    auto other = up.find(6);
    if (old == down.end() || other == up.end()) return -1;
    auto saved = &old->second;
    std::swap(down, up);
    if (down.key_comp().descending || !up.key_comp().descending) return -2;
    if (other != down.begin() || old != up.find(3)) return -3;
    if ((++other)->first != 8 || (++old)->first != 2 || ++old != up.end()) return -4;
    Table moved(std::move(down));
    if (moved.key_comp().descending || moved.begin()->first != 6 || moved.rbegin()->first != 8) return -5;
    moved = std::move(up);
    if (!moved.key_comp().descending || &moved.at(3) != saved) return -6;
    if (moved.begin()->first != 4 || moved.rbegin()->first != 2) return -7;
    if (moved.erase(3) != 1 || moved.lower_bound(3)->first != 2) return -8;
    return moved.at(4) + moved.rbegin()->first;
}
