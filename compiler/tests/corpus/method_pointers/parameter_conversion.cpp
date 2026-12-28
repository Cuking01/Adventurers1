struct Score {
    template <class T> operator T() const { return T(7); }
};
int apply(int (Score::*read)() const) {
    return (Score{}.*read)();
}
int main() {
    return apply(&Score::operator int);
}
