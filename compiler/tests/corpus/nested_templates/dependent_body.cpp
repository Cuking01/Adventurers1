template <class Value> struct Counter {
    template <class Bonus> struct Entry;
    static constexpr int total(Value n) {
        Entry<int> item{n, 6};
        return item.read();
    }
};
template <class V> template <class B> struct Counter<V>::Entry {
    V value;
    B amount;
    constexpr int read() const { return int(value) + int(amount); }
};
static_assert(Counter<int>::total(4) == 10);
int main() {
    Counter<int>::Entry<double> item{8, 3.0};
    return item.read() + Counter<double>::total(5.5);
}
