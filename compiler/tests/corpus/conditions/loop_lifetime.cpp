int live = 0, dropped = 0, errors = 0;

struct Guard {
    int value;
    Guard(int n) : value(n) { ++live; }
    ~Guard() {
        --live;
        ++dropped;
    }
    explicit operator bool() const { return value > 0; }
};

int main() {
    int i = 3;
    for (Guard init{10}; Guard gate{i}; --i) {
        Guard body{init.value};
        if (live != 3) ++errors;
        if (gate.value == 2) continue;
        if (gate.value == 1) break;
    }
    if (live != 0 || i != 1) ++errors;
    i = 3;
    while (Guard gate{i--}) {
        if (live != 1) ++errors;
        if (gate.value > 1) continue;
    }
    return errors * 100 + live * 10 + dropped;
}
