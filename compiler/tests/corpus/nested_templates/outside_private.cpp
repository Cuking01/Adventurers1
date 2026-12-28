class Book {
    using Count = int;
    static constexpr int initial = 6;
    template <class T> struct Meter;
    friend int inspect();

  public:
    template <class T> static constexpr int sample(T n) {
        Meter<T> meter{n};
        return meter.total();
    }
};
template <class Value> struct Book::Meter {
    Value n;
    constexpr Count total() const { return initial + int(n); }
};
template <> struct Book::Meter<int> {
    Count n;
    constexpr Count total() const { return initial * n; }
};
int inspect() {
    Book::Meter<int> m{2};
    return m.total();
}
static_assert(Book::sample(3) == 18);
int main() {
    return inspect() + Book::sample(1.5);
}
