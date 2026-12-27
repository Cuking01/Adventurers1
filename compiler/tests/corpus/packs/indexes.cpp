template <int... I> struct Sequence {};
template <int N, int... I> struct Indices {
    using type = typename Indices<N - 1, N - 1, I...>::type;
};
template <int... I> struct Indices<0, I...> {
    using type = Sequence<I...>;
};
template <int... I> int score(const int* values, Sequence<I...>) {
    return (0 + ... + (values[I] * (I + 1)));
}
int main() {
    int values[4] = {7, 1, 5, 8};
    return score(values, Indices<4>::type{}) + score(nullptr, Sequence<>{});
}
