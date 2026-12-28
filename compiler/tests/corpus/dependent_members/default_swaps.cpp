template <int X, int Y> struct Policy {
    template <int I, int J> int score(int a = I + J, int b = X + Y);
};
template <int I, int J> template <int Y, int X> int Policy<I, J>::score(int v, int n) {
    return I * J + X * Y + v + n;
}

int main() {
    return Policy<2, 3>{}.score<4, 5>();
}
