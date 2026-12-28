struct Offset {
    int base = 2;
};
struct Weight {
    int points = 3;
    virtual operator int() const { return points; }
};
struct Score : Offset, Weight {
    operator int() const override { return base + points; }
};

int main() {
    auto read = &Weight::operator int;
    Score base;
    base.points = 7;
    return (base.*read)();
}
