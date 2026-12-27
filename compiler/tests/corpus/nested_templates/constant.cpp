template <int N> struct Scale {
    template <int M> static constexpr int factor = N * M;
};
static_assert(Scale<3>::factor<2> == 6);
template <class T> constexpr int get() {
    return T::template factor<5>;
}
int main() {
    return Scale<2>::factor<6> + get<Scale<9>>();
}
