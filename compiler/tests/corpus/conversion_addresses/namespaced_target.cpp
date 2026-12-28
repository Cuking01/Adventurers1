namespace points {
struct Item {
    int v;
};
} // namespace points
struct Score {
    operator points::Item() const { return {3}; }
};

int main() {
    auto read = &Score::operator points::Item;
    return (Score{}.*read)().v;
}
