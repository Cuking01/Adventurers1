struct Score {
    explicit operator bool() const { return true; }
};

int main() {
    auto read = &Score::operator bool;
    return (Score{}.*read)() ? 5 : 7;
}
