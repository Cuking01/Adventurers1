struct Score {
    operator int() const { return 3; }
};

int main() {
    auto read = &Score::operator int;
    return (Score{}.*read)();
}
