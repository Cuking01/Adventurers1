int live = 0, order = 0;
struct Guard {
    int n;
    Guard(int id) : n(id) { ++live; }
    Guard(const Guard&) = delete;
    ~Guard() {
        --live;
        order = order * 10 + n;
    }
};
int data[2] = {5, 7};
using List = int[2];
List& get(Guard) {
    return data;
}
int run(bool a) {
    int total = 0;
    {
#if __cpp_range_based_for >= 202211L
        for (int value : (Guard{1}, a ? (Guard{2}, get(Guard{5})) : (Guard{3}, get(Guard{6})))) {
#else
        Guard one{1};
        Guard branch{a ? 2 : 3};
        for (int value : get(Guard{a ? 5 : 6})) {
#endif
            if (live != 2) return -1;
            total += value;
            break;
        }
    }
    return live == 0 ? total : -2;
}
int main() {
    int a = run(true);
    int b = run(false);
    if (live != 0 || a != 5 || b != 5) return -10;
    return order;
}
