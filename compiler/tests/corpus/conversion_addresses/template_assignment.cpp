struct Score {
    template <class T> operator T() const { return T(7); }
};

int main() {
    int (Score::*read)() const = nullptr;
    read = &Score::operator int;
    return (Score{}.*read)();
}
