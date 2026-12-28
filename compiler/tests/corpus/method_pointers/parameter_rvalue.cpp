struct Score {
    int points;
    int read() && { return points; }
};
int apply(int (Score::*read)() &&) {
    return (Score{4}.*read)();
}
int main() {
    return apply(&Score::read);
}
