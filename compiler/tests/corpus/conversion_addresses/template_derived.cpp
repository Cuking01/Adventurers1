struct Base {
    operator int() const { return 5; }
};
struct Score : Base {
    template <class T> operator T() const { return T(3); }
};

int main() {
    int (Score::*read)() const = &Score::operator int;
    return (Score{}.*read)();
}
