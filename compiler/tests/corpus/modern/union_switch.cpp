union Value {
    int i;
    double weight;
    int slots[3];
};
struct Entry {
    Value u;
    int x;
};
constexpr Value get(int n) {
    Value u{n};
    u.weight = 3.5;
    for (int i = 0; i < 3; ++i)
        u.slots[i] = n + i;
    Value v{0};
    v = u;
    return v;
}
constexpr Entry entry{get(7), 9};
static_assert(entry.u.slots[2] == 9);
constexpr int test() {
    auto item = entry;
    auto& ref = item.u;
    int n = ref.slots[0] + ref.slots[1] + ref.slots[2];
    ref.weight = 3.5;
    return int(item.u.weight * 2) + n;
}
static_assert(test() == 31);
int main() {
    return test() + entry.u.slots[1];
}
