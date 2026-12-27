struct Limits {
    static constexpr int cap = 7;
    constexpr auto make() const {
        return [] { return cap; };
    }
    constexpr auto multiplier() const {
        return [=](auto count) { return cap * count; };
    }
};
// Neither closure needs the temporary receiver to remain alive.
constexpr auto read = Limits{}.make();
constexpr auto score = Limits{}.multiplier();
static_assert(read() == 7 && score(3) == 21);
int main() {
    return read() + score(4);
}
