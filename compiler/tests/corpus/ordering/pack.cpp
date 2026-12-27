template <class... Ts> constexpr int pack(Ts...) {
    return 10 + sizeof...(Ts);
}
template <class T, class... Ts> constexpr int pack(T, Ts...) {
    return 20 + sizeof...(Ts);
}
template <class T> constexpr int pack(T) {
    return 30;
}
template <class A, class B> constexpr int pack(A, B) {
    return 40;
}
template <class A> constexpr int pack(A, A) {
    return 50;
}
static_assert(pack() == 10);
static_assert(pack(1) == 30);
static_assert(pack(1, 2.) == 40);
static_assert(pack(1, 2) == 50);
static_assert(pack(1, 2, 3) == 22);
int main() {
    return pack() + pack(1) + pack(1, 2.) + pack(1, 2) + pack(1., 2, 3);
}
