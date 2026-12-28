template <class T> struct Slot {
    T n;
};
template <> struct Slot<int> {
    int bonus = 3;
};
template struct Slot<int>;
int main() {
    return Slot<int>{}.bonus;
}
