template <class T> struct Team {
    template <class U = T> struct Slot {
        U n = 4;
    };
};
int main() {
    Team<int>::Slot slot;
    return slot.n;
}
