int live = 0, order = 0;
struct Tray {
    int n;
    int data[3];
    Tray(int id) : n(id), data{id, id + 1, id + 2} { ++live; }
    Tray(const Tray&) = delete;
    ~Tray() {
        --live;
        order = order * 10 + n;
    }
    const int* begin() const { return data; }
    const int* end() const { return data + 3; }
    const Tray& get() const { return *this; }
};
const Tray& view(const Tray& t) {
    return t;
}
int run(bool early) {
    int total = 0;
    {
#if __cpp_range_based_for >= 202211L
        for (int value : view(Tray{3}.get())) {
#else
        // Older hosts keep the intermediate alive explicitly.
        Tray saved{3};
        for (int value : view(saved.get())) {
#endif
            if (live != 1) return -1;
            if (value == 3) continue;
            total += value;
            if (early) return total;
        }
    }
    return live == 0 ? total : -2;
}
int main() {
    int a = run(true);
    if (live != 0 || order != 3 || a != 4) return -10;
    int b = run(false);
    if (live != 0 || order != 33 || b != 9) return -20;
    return order * 100 + a * 10 + b;
}
