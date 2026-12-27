struct Ticket {
    int count;
    constexpr operator int() { return ++count; }
    constexpr operator int() const { return 2 * count; }
};
constexpr Ticket seed{4};
constexpr int use(Ticket ticket) {
    const Ticket& view = ticket;
    int first = ticket;
    int second = view;
    int last = ticket.operator int();
    return first * 100 + second * 10 + last;
}
static_assert(use(seed) == 606);
static_assert(int(seed) == 8);
int main() {
    return use(Ticket{2}) + int(seed);
}
