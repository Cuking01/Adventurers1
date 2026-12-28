struct Score {
    int points;
    template <class T> operator T*() { return &points; }
};

int main() {
    int* (Score::*read)() = &Score::operator int*;
    Score score{3};
    *(score.*read)() += 2;
    return score.points;
}
