struct Score {
    template <class T> explicit constexpr operator T() const { return T(4); }
};
constexpr int (Score::*read)() const = &Score::operator int;
constexpr int points = (Score{}.*read)();

int main() {
    return points;
}
