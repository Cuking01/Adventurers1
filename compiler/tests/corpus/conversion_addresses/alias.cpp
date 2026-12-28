struct Score {
    using Count = int;
    operator Count() const { return 3; }
};

int main() {
    auto read = &Score::operator Score::Count;
    return (Score{}.*read)();
}
