template <class T> struct Slot {
    int read(T n = 5) const { return n + 1; }
};
template int Slot<int>::read(int) const;
int main() {
    return Slot<int>{}.read();
}
