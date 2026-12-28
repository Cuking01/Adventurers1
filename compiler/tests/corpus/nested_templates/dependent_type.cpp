template <class Value> struct Weight {
    template <Value N> struct Scale;
};
template <class T> template <T Coefficient> struct Weight<T>::Scale {
    static constexpr T apply(T n) { return n * Coefficient; }
};
static_assert(Weight<int>::Scale<3>::apply(6) == 18);
int main() {
    return int(Weight<unsigned>::Scale<4>::apply(5)) + Weight<int>::Scale<2>::apply(7);
}
