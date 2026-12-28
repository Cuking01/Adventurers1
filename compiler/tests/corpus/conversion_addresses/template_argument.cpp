struct Score {
    template <class T> operator T() const { return T(7); }
};
using Read = int (Score::*)() const;
int apply(Read read) {
    return (Score{}.*read)();
}

int main() {
    return apply(&Score::operator int);
}
