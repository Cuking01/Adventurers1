struct Score {
    template <class T> operator T() const { return T(2); }
    template <class T> operator T() { return T(3); }
};

int main() {
    int (Score::*read)() const = &Score::operator int;
    int (Score::*other)() = &Score::operator int;
    return (Score{}.*read)() + (Score{}.*other)();
}
