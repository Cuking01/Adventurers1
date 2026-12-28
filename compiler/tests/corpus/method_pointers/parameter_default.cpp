struct Rating {
    int score(int n) const { return n + 4; }
    int score() const { return 3; }
};
int apply(int (Rating::*score)(int) const = &Rating::score) {
    return (Rating{}.*score)(5);
}
int main() {
    return apply() + apply(&Rating::score);
}
