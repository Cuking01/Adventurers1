template <class T> struct Slot {
    int score(T x) const { return x + 1; }
    int bonus(T x) const { return x.bonus; }
};
template int Slot<int>::score(int) const;
int main() {
    return Slot<int>{}.score(4);
}
