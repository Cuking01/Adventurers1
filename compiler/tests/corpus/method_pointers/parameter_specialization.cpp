template <int N> struct Scale {
    int score(int points) const { return N * points; }
};
int apply(int (Scale<3>::*score)(int) const) {
    return (Scale<3>{}.*score)(5);
}
int main() {
    return apply(&Scale<3>::score);
}
