template <class T> struct Slot {
    static constexpr int read(T n) { return n + 2; }
};
template int Slot<int>::read(int);
static_assert(Slot<int>::read(4) == 6);
int main() {
    return Slot<int>::read(3);
}
