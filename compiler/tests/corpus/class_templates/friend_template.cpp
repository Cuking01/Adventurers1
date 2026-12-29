namespace demo {
template<class K, class T, class Compare = int>
class Table {
    int value;
    template<class, class, class> friend class Table;
public:
    constexpr explicit Table(int n) : value(n) {}
    template<class C>
    constexpr void merge(Table<K, T, C>& other) {
        value += other.value;
        other.value = 0;
    }
    constexpr int get() const { return value; }
};

class Secret {
    int value = 4;
    template<class> friend struct Inspector;
};

template<class T> struct Inspector {
    static constexpr int read(const Secret& data) { return data.value; }
};
template<class T> struct Inspector<T*> {
    static constexpr int read(const Secret& data) { return 2 * data.value; }
};
}

constexpr int score() {
    demo::Table<int, double> a{12};
    demo::Table<int, double, unsigned> b{18};
    a.merge(b);
    demo::Secret s{};
    return a.get() - b.get() + demo::Inspector<int>::read(s) + demo::Inspector<double*>::read(s);
}
static_assert(score() == 42);
int main() { return score(); }
