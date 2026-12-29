struct Packed {
    static constexpr unsigned mask = 0x1fffffu;
    static constexpr unsigned equal = 0x1fffffu;
    static unsigned extract(unsigned x) { return (x >> 21) & mask; }
};

constexpr unsigned other = Packed::mask;
constexpr double scale = 1.5;
const unsigned* saved = &Packed::mask;
const unsigned& bound = Packed::equal;
const unsigned* address(const unsigned& value) { return &value; }
const unsigned& select(bool left) { return left ? Packed::mask : Packed::equal; }
const unsigned& step() {
    static constexpr unsigned n = 7;
    return n;
}
int main() {
    if (address(Packed::mask) != &Packed::mask || address(select(true)) != &Packed::mask) return 1;
    if (&select(false) != &Packed::equal || &Packed::equal == &Packed::mask || &other == &Packed::mask) return 2;
    if (address(step()) != &step()) return 3;
    if (saved != &Packed::mask || &bound != &Packed::equal) return 4;
    return int(Packed::extract(28u << 21) * scale);
}
