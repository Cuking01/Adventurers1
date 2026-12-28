template <class> struct Slot {};
template <class T> struct Slot<T*> {
    int read(T value) const { return value + 1; }
};
template struct Slot<int*>;
int main() {
    return Slot<int*>{}.read(7);
}
