template <class... T> struct Pack {};
template <class T> int pick(T&, T&) {
    return 1;
}
template <class... T> int pick(Pack<T...>&, Pack<T...>&) {
    return 2;
}
int main() {
    Pack<int, double> a, b;
    return pick(a, b);
}
