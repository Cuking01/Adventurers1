#include <map>
int live;
struct Item {
    int n;
    Item(int a, int b) : n(a + b) { ++live; }
    Item(const Item&) = delete;
    Item(Item&&) = delete;
    ~Item() { --live; }
};
int main() {
    int total = 0;
    {
        std::map<int, Item> m;
        m.try_emplace(10, 3, 4);
        auto pos = m.try_emplace(12, 1, 2);
        m.try_emplace(8, 2, 6);
        auto again = m.try_emplace(12, 9, 9);
        if (again.second || live != 3 || pos.first->second.n != 3) return -1;
        auto* addr = &pos.first->second;
        m.erase(10);
        if (live != 2 || addr != &m.at(12)) return -2;
        m.clear();
        if (live || !m.empty()) return -3;
        m.try_emplace(8, 17, 25);
        total = m.begin()->second.n;
    }
    return live ? -4 : total;
}
