struct Party {
    static constexpr int capacity = 3;
    template <class T = int, class U = T, int N = capacity> struct Row;
};

template <class Entry, class Value, int Count> struct Party::Row {
    Entry base;
    Value values[Count];
    static constexpr int size = Count;
    constexpr int score() const { return int(base) + int(values[size - 1]); }
};

constexpr Party::Row<> basic{2, {1, 4, 7}};
static_assert(basic.size == 3 && basic.score() == 9);
int main() {
    Party::Row<double, int, 2> bonus{5.5, {3, 4}};
    return basic.score() * 10 + bonus.score();
}
