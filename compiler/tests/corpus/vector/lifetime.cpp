#include <vector>
#include <utility>
int live;
struct Item {
    int x;
    explicit Item(int v) : x(v) { ++live; }
    Item(const Item& o) : x(o.x) { ++live; }
    Item(Item&& o) : x(o.x) { ++live; o.x = -1; }
    Item& operator=(const Item& o) { x = o.x; return *this; }
    Item& operator=(Item&& o) { x = o.x; o.x = -1; return *this; }
    ~Item() { --live; }
};
int main() {
    int result = 0;
    {
        std::vector<Item> v;
        for (int i = 0; i < 8; ++i) v.emplace_back(i);
        v.push_back(v.back());
        v.resize(16, v[3]);
        std::vector<Item> w(v);
        std::vector<Item> r(std::move(v));
        r.shrink_to_fit();
        r.emplace(r.begin(), r.back().x);
        w.erase(w.begin(), w.begin() + 2);
        if (live != 31) return -1;
        result = w[6].x * 100 + r[16].x * 10 + r.front().x;
        w = std::move(r);
        if (live != 17) return -2;
        w.clear();
        if (live != 0 || w.capacity() < 17) return -3;
    }
    return live == 0 ? result : -4;
}
