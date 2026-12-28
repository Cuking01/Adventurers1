template <class T> struct Slot {
    T n;
    int read(T x) & { return n + x; }
    int read(T x) const& { return n * x; }
};
template int Slot<int>::read(int) const&;
int main() {
    const Slot<int> slot{3};
    return slot.read(5);
}
