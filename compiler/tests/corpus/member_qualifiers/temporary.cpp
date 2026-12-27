struct Cell {
    int n;
    constexpr int take() & { return n; }
    constexpr int take() const& { return n + 10; }
    constexpr int take() && { return ++n + 20; }
    constexpr int take() const&& { return n + 30; }
};
struct Row {
    Cell cells[2];
};
struct View {
    Cell& cell;
};

constexpr int select() {
    Cell c{2};
    const Cell fixed{4};
    int a = static_cast<Cell>(c).take();
    int b = (true ? c : fixed).take();
    int d = (false ? fixed : Cell{5}).take();
    int e = Row{{{6}, {7}}}.cells[1].take();
    return a + b + d + e + c.n;
}

static_assert(select() == 100);
int main() {
    Cell x{9};
    return select() + View{x}.cell.take();
}
