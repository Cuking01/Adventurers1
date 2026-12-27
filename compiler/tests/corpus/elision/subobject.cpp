struct Counter {
    int n;
    Counter(int v) : n(v) {}
    Counter(const Counter& x) : n(x.n + 1) {}
    Counter(Counter&& x) : n(x.n + 2) { x.n = 0; }
};
struct Slot { Counter value{7}; };

Counter fromMember() {
    Slot local;
    return local.value;
}

Counter fromStatic() {
    static Counter shared(4);
    return shared;
}

Counter fromAlias(Counter& c) { return c; }

int main() {
    Counter owned(3);
    return fromMember().n * 1000 + fromStatic().n * 100 + fromAlias(owned).n * 10 + owned.n;
}
