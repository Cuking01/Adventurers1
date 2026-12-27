template <class T> struct Box {
    T value;
};
template <template <class> class C> int read(C<int> v) {
    return v.value;
}

int main() {
    int (*op)(Box<int>) = &read<Box>;
    auto sum = [op](int n) { return op(Box<int>{n}) + read<Box>(Box<int>{1}); };
    return sum(6);
}
