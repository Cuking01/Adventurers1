struct Score {
    template <class T> constexpr operator T() const { return T(7); }
};
constexpr int (Score::*read)() const = &Score::operator int;
constexpr int points = (Score{}.*read)();

int main() {
    return points;
}
