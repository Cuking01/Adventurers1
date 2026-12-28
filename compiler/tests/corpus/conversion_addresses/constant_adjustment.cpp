struct Offset {
    int base = 2;
};
struct Weight {
    int points = 3;
    constexpr operator int() const { return points; }
};
struct Score : Offset, Weight {};
constexpr int (Score::*read)() const = &Weight::operator int;
constexpr int fixed = (Score{}.*read)();

int main() {
    Score base;
    base.points = 7;
    return fixed + (base.*read)();
}
