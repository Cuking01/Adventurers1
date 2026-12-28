template <class T> struct Slot {
    T n = 7;
    template <class U> int read(U hint) const { return n + hint.bonus; }
    int read() const { return n; }
};
template struct Slot<int>;
int main() {
    return Slot<int>{}.read();
}
