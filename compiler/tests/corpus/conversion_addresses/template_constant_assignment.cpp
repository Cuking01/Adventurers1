struct Score {
    template <class T> constexpr operator T() const { return T(7); }
};
constexpr int evaluate() {
    int (Score::*read)() const = nullptr;
    read = &Score::operator int;
    return (Score{}.*read)();
}
constexpr int points = evaluate();

int main() {
    return points;
}
