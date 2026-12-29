struct Value {
    int key, mapped;
    constexpr Value(int k, int v) : key(k), mapped(v) {}
};
struct Aggregate { int key, mapped; };

constexpr int insert(Value&) { return -1; }
constexpr int insert(const Value&) { return -2; }
constexpr int insert(Value&& v) { return v.key + v.mapped; }

constexpr int aggregate(const Aggregate&) { return -3; }
constexpr int aggregate(Aggregate&& v) { return v.key * v.mapped; }

constexpr int qualification(const Value&&) { return -4; }
constexpr int qualification(Value&&) { return 9; }

constexpr int check() {
    Value v{4, 8};
    const Value cv{5, 7};
    if (insert({v}) != -1 || insert({cv}) != -2) return -5;
    if (insert({5, 7}) != 12 || aggregate({3, 7}) != 21) return -6;
    return insert({5, 7}) + aggregate({3, 7}) + qualification({1, 2});
}
static_assert(check() == 42);

int main() {
    return check();
}
