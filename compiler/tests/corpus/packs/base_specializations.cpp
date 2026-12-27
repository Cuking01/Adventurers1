template <class T> struct Cell {
    T value;
    Cell(T v) : value(v) {}
};
template <class... T> struct Row : Cell<T>... {
    int extra;
    Row(int add, T... v) : Cell<T>{v}..., extra(add) {}
    template <class U> U get() { return static_cast<Cell<U>&>(*this).value; }
};
int main() {
    Row<int, double> r(4, 5, 6.5);
    Row<> empty(1);
    return r.extra + empty.extra + r.get<int>() + int(r.get<double>() * 2);
}
