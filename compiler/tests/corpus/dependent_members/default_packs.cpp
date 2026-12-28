template <int... I> struct Policy {
    template <int... X> int score(int x = sizeof...(X) + sizeof...(I));
};
template <int... X> template <int... I> int Policy<X...>::score(int y) {
    return y;
}

int main() {
    return Policy<3, 4>{}.score<4>();
}
