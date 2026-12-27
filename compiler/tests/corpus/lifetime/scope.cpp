int log_value = 0;

struct Guard {
    int mark;
    Guard(int n) : mark(n) {}
    ~Guard() { log_value = log_value * 10 + mark; }
};

int visit(bool early) {
    Guard outer(1);
    if (early) {
        Guard first(2);
        return log_value;
    }
    for (int i = 0; i < 3; ++i) {
        Guard local(3 + i);
        if (i == 0) continue;
        if (i == 1) break;
    }
    return log_value;
}

int main() {
    int x = visit(true);
    int y = visit(false);
    return log_value + y * 10000 + x;
}
