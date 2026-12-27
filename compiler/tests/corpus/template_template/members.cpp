template <class T> struct Slot {
    T n;
};
template <template <class> class Storage> struct Stats {
    template <class U> using Item = Storage<U>;
    template <class U> constexpr int score(Storage<U> x) const { return int(x.n) * 2; }
};
template <template <class> class Store> struct Value {
    Store<int> data;
};
template <class Owner> using From = Value<Owner::template Item>;

int main() {
    Stats<Slot> stats{};
    From<Stats<Slot>> a{{3}};
    Value<Stats<Slot>::Item> b{{4}};
    return stats.score(a.data) + stats.score(b.data);
}
