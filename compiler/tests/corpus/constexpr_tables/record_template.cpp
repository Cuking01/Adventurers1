template<class T, int N>
struct Table {
    T data[N];
    constexpr T lookup(int i) const { return data[i]; }
    constexpr void add(int i, T value) { data[i] += value; }
};

constexpr Table<int, 4> costs{3, 4, 8, 9};
constexpr int sim(int i) {
    Table<int, 2> temp{{2, 7}};
    temp.add(1, costs.lookup(i));
    return temp.lookup(0) + temp.lookup(1);
}

static_assert(costs.lookup(2) == 8 && sim(3) == 18);
int main() {
    return sim(1) + costs.data[0];
}
