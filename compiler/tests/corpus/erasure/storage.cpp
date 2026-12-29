#include <any>
#include <functional>
#include <utility>

struct Small {
    const int n;
    int operator()(int value) const { return n + value; }
};
struct Large {
    const int n;
    int padding[6];
    int operator()(int value) const { return n - value; }
};
int main() {
    std::function<int(int)> fn;
    std::any item;
    for (int n = 0; n < 6; ++n) {
        fn = Small{n};
        auto p = fn.target<Small>();
        if (!p || p->n != n) return -1;
        fn = *p;
        item = *fn.target<Small>();
        item = std::any_cast<const Small&>(item);
        if (std::any_cast<Small>(&item)->n != n || fn(2) != n + 2) return -2;
        fn = Large{n, {}};
        auto q = fn.target<Large>();
        if (!q || q->n != n || fn.target<Small>()) return -3;
        fn = *q;
        item = *fn.target<Large>();
        auto moved = std::move(item);
        if (std::any_cast<const Large&>(moved).n != n || fn(2) != n - 2) return -4;
        fn = nullptr;
        item = std::move(moved);
        if (fn || !item.has_value()) return -5;
    }
    return 42;
}
