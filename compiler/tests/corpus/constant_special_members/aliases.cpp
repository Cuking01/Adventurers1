struct Ticket {
    int& count;
    constexpr Ticket(int& value) : count(value) {}
    constexpr Ticket(const Ticket& other) : count(other.count) { ++count; }
};
struct Game {
    Ticket ticket;
};
constexpr int run() {
    int plays = 2;
    Game source{Ticket{plays}};
    Game copy = source;
    ++copy.ticket.count;
    return plays * 10 + source.ticket.count;
}
static_assert(run() == 44);
int main() {
    return run();
}
