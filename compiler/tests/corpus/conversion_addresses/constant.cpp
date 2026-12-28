struct Score {
    constexpr operator int() const { return 3; }
};
constexpr auto read = &Score::operator int;
constexpr int fixed = (Score{}.*read)();

int main() {
    return fixed + (Score{}.*read)();
}
