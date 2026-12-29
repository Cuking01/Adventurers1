#include <map>
#include <unordered_set>

struct Id {
    int n;
    explicit Id(int v) : n(v) {}
};
struct Order {
    bool operator()(const Id& x, const Id& y) const { return x.n < y.n; }
    bool operator()(const Id& x, int y) const { return x.n < y; }
    bool operator()(int x, const Id& y) const { return x < y.n; }
};
struct OpenOrder : Order { using is_transparent = void; };
struct Hash {
    std::size_t operator()(const Id& x) const { return x.n; }
    std::size_t operator()(int n) const { return n; }
};
struct OpenHash : Hash { using is_transparent = void; };
struct Equal {
    bool operator()(const Id& x, const Id& y) const { return x.n == y.n; }
    bool operator()(const Id& x, int y) const { return x.n == y; }
    bool operator()(int x, const Id& y) const { return x == y.n; }
};
struct OpenEqual : Equal { using is_transparent = void; };

template<class Table>
concept ByNumber = requires(const Table& t) { t.find(1); t.contains(1); t.count(1); t.equal_range(1); };
static_assert(ByNumber<std::map<Id, int, OpenOrder>>);
static_assert(!ByNumber<std::map<Id, int, Order>>);
static_assert(ByNumber<std::unordered_set<Id, OpenHash, OpenEqual>>);
static_assert(!ByNumber<std::unordered_set<Id, Hash, OpenEqual>>);
static_assert(!ByNumber<std::unordered_set<Id, OpenHash, Equal>>);

int main() {
    std::map<Id, int, OpenOrder> table;
    table.try_emplace(Id(3), 8);
    std::unordered_set<Id, OpenHash, OpenEqual> seen;
    seen.emplace(3);
    return seen.contains(3) ? table.find(3)->second : -1;
}
