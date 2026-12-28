struct Track {
    int& value;
    const int& weight;
    constexpr Track(int& n, const int& w) : value(n), weight(w) {}
    constexpr int apply() const {
        value += weight;
        return value;
    }
};
constexpr int exercise(int n) {
    const int scale = 4;
    Track first(n, scale);
    const Track other = first;
    other.value = 9;
    auto [value, weight] = other;
    int a = first.apply();
    ++value;
    return n * 100 + a * 10 + weight;
}
static_assert(exercise(1) == 1534);
int main() {
    return exercise(3);
}
