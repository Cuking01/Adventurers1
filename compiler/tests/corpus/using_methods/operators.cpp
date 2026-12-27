struct Indexed {
    int n;
    int operator[](int x) const { return n + x; }
    int operator+(int x) const { return n + 2 * x; }
};
struct Weighted {
    int n;
    int operator[](double x) const { return n + int(x); }
    int operator+(double x) const { return n + int(3 * x); }
};
struct Scores : Indexed, Weighted {
    using Indexed::operator[], Weighted::operator[];
    using Indexed::operator+, Weighted::operator+;
};
int main() {
    const Scores x{{3}, {5}};
    return x[1] + x[1.0] + (x + 3) + (x + 2.0);
}
