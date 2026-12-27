class Cost {
  protected:
    int value;
    constexpr explicit Cost(int n) : value(n) {}
    constexpr int read() const { return value; }
};
struct Marker {
    int x;
};
struct Rating : Marker, Cost {
    constexpr Rating(int n) : Marker{4}, Cost(n) {}
    constexpr int score() {
        return [&] {
            ++value;
            auto f = [this](int k) { return read() + k; };
            return f(x);
        }();
    }
};
static_assert(Rating(9).score() == 14);
int main() {
    return Rating(8).score();
}
