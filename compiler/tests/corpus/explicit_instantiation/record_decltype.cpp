template <class T> struct Slot {
    T n;
    int read() const { return int(n); }
};
template struct Slot<decltype(4 + 5)>;
int main() {
    return Slot<int>{9}.read();
}
