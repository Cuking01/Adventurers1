struct Base {
    template <class T> operator T() const { return T(3); }
};
struct Score : Base {
    operator int() const { return 5; }
};

int main() {
    int (Score::*read)() const = &Score::operator int;
    return (Score{}.*read)();
}
