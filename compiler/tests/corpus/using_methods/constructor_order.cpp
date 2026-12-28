int trace = 0;
int note(int n) {
    trace = 10 * trace + n;
    return n;
}
struct Ticket {
    int cost;
    Ticket(int n) : cost(note(n)) {}
    Ticket(const Ticket&) = delete;
    Ticket(Ticket&&) = delete;
    ~Ticket() { note(7); }
};
struct Start {
    int first = note(2);
};
struct Move {
    int power;
    Move(Ticket t) : power(t.cost + note(3)) {}
};
struct Finish {
    int last = note(4);
};
struct Turn : Start, Move, Finish {
    using Move::Move;
    int total = first + power + last + note(5);
};
int main() {
    Turn t{Ticket(1)};
    return trace + t.total;
}
