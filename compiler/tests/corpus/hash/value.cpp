#include <unordered_map>
#include <unordered_set>
int live;
struct Item {
    int n;
    Item(int a, int b) : n(a * b) { ++live; }
    Item(const Item&) = delete;
    Item(Item&&) = delete;
    ~Item() { --live; }
};
int main() {
    int result;
    {
        std::unordered_map<int, Item> m;
        m.try_emplace(2, 6, 7);
        m.try_emplace(2, 4, 2);
        auto* p = &m.at(2);
        m.reserve(19);
        if (&m.at(2) != p || live != 1) return -1;
        result = p->n;
        m.clear();
        if (live) return -2;
        m.try_emplace(10, 1, 1);
    }
    std::unordered_set<double> values;
    values.emplace(-0.0);
    if (values.emplace(0.0).second || !values.contains(0.0)) return -3;
    return live ? -4 : result;
}
