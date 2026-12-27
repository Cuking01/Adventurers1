template <class T> struct [[nodiscard]] Result {
    T value;
    explicit Result(T input) : value(input) {}
};
template <class T> struct [[nodiscard]] Result<T*> {
    T* value;
    explicit Result(T* input) : value(input) {}
};
template <class T> [[nodiscard]] T keep(T x, [[maybe_unused]] int hint) { return x; }

int main() {
    auto r = Result(8);
    Result<int*> p(&r.value);
    auto copy = keep(r, 2);
    return *p.value + copy.value;
}
