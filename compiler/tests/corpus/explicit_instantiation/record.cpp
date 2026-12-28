template <class T> struct Slot {
    T n;
    Slot() = default;
    Slot(const Slot&) = delete;
    Slot(T value) : n(value) {}
    ~Slot() = default;
    int read() const { return n; }
};
template struct Slot<int>;
int main() {
    return Slot<int>{7}.read();
}
