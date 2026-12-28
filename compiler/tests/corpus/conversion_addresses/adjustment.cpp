struct Offset {
    int base = 2;
};
struct Weight {
    int points = 3;
    operator int() const { return points; }
};
struct Score : Offset, Weight {};

int main() {
    int (Score::*read)() const = &Weight::operator int;
    Score base;
    base.points = 7;
    return (base.*read)();
}
