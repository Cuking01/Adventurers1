struct Score {
    template <class T> operator T() & { return T(3); }
    template <class T> operator T() && { return T(5); }
};

int main() {
    int (Score::*read)()& = &Score::operator int;
    int (Score::*other)()&& = &Score::operator int;
    Score score;
    return (score.*read)() + (Score{}.*other)();
}
