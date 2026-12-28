struct Score {
    operator int() & { return 3; }
    operator int() && { return 6; }
};

int main() {
    int (Score::*read)()& = &Score::operator int;
    int (Score::*other)()&& = &Score::operator int;
    Score base;
    return (base.*read)() + (Score{}.*other)();
}
