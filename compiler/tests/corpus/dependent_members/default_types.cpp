using Y = double;
struct Policy {
    template <class T, class U = Y> int score(int v = int(U(1.5) * 4));
};
template <class Y, class Z> int Policy::score(int x) {
    return x + int(Y{1});
}

int main() {
    return Policy{}.score<int>();
}
