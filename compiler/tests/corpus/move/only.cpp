struct Ticket {
    int number;
    Ticket(int id) : number(id) {}
    Ticket(const Ticket&) = delete;
    Ticket(Ticket&& other) : number(other.number) { other.number = 0; }
};

int redeem(Ticket ticket) { return ticket.number * 3; }

int main() {
    Ticket claim(8);
    int reward = redeem(static_cast<Ticket&&>(claim));
    return claim.number * 100 + reward;
}
