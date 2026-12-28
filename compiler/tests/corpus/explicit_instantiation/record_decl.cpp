template <class T> struct Slot {
    int score(T x) const;
    int read() const { return 7; }
};
template struct Slot<int>;
int main() {
    return Slot<int>{}.read();
}
