struct Score {
    template <class T> operator T() const { return T(7); }
};

int main() {
    int (Score::*read)() const = &Score::operator int;
    return (Score{}.*read)();
}
