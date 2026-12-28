struct Count {
    int value;
};
struct Cell {
    Count n;
    constexpr operator Count&() & { return n; }
    constexpr operator const Count&() const& { return n; }
};
constexpr Count& update(Count& a) {
    ++a.value;
    return a;
}
constexpr int run(int i) {
    Cell cell{{i}};
    const Cell& fixed = cell;
    Count& alias = cell;
    const Count& view = fixed;
    Count copy = cell;
    update(cell).value += 3;
    ++static_cast<Count&>(cell).value;
    if (&alias != &cell.n || &view != &alias) return -1;
    return view.value * 10 + copy.value;
}
static_assert(run(3) == 83);
int main() {
    return run(4);
}
