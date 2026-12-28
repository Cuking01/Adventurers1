namespace rules {
struct Weight {
    int value;
};
} // namespace rules
struct Score {
    template <class T> operator T() const { return T{3}; }
};

int main() {
    rules::Weight (Score::*read)() const = &Score::operator rules::Weight;
    return (Score{}.*read)().value;
}
