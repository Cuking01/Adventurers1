struct Gauge {
    int n;
    constexpr auto reader() const {
        return [this] { return n; };
    }
};
constexpr Gauge gauge{2};
constexpr auto read = gauge.reader();
static_assert(read() == 2);
int main() {
    return read();
}
