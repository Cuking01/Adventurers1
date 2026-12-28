struct Score {
    virtual operator int() const { return 3; }
};
struct Boost : Score {
    operator int() const override { return 8; }
};

int main() {
    auto read = &Score::operator int;
    Boost points;
    return (points.*read)();
}
