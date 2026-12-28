template <class Value> class History {
    using Count = Value;
    static constexpr int limit = 9;
    template <class T> struct Entry;

  public:
    static int score(Count value) {
        Entry<int> item{value};
        return item.scaled();
    }
};
template <class V> template <class U> struct History<V>::Entry {
    Count amount;
    U scaled() const { return U(amount) * limit; }
};
int main() {
    return History<int>::score(3) + History<double>::score(2.5);
}
