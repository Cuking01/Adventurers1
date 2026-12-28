struct Score {
    template <class T> operator T() const { return T(7); }
};
using Read = int (Score::*)() const;
Read select() {
    return &Score::operator int;
}

int main() {
    auto read = select();
    return (Score{}.*read)();
}
