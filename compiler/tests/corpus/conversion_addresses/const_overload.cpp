struct Score {
    operator int() { return 3; }
    operator int() const { return 6; }
};

int main() {
    int (Score::*read)() = &Score::operator int;
    int (Score::*other)() const = &Score::operator int;
    return (Score{}.*read)() + (Score{}.*other)();
}
