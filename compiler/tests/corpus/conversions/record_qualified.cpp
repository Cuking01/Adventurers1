struct Count {
    int n;
};
struct Named {
    Count c;
    explicit operator Count&() & { return c; }
    explicit operator const Count&() const& { return c; }
};
struct Read {
    Count c;
    operator Count() && { return {c.n + 1}; }
    operator Count() const& { return c; }
};
struct Pair {
    Count c;
    operator Count() { return {99}; }
    operator Count&() { return c; }
};
int main() {
    Named cell{{1}};
    const auto& fixed = cell;
    Count& a(cell);
    const Count& b(fixed);
    ++static_cast<Count&>(cell).n;
    if (&a != &b || a.n != 2) return -1;
    Read reader{{5}};
    Count x = reader;
    Count y = Read{{5}};
    Pair pair{{4}};
    const Count& alias = pair;
    pair.c.n = 8;
    return x.n * 1000 + y.n * 100 + alias.n * 10 + b.n;
}
