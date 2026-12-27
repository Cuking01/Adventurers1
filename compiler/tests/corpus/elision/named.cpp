struct Ticket {
    int value;
    Ticket(int amount) : value(amount) {}
    Ticket(const Ticket&) = delete;
    Ticket(Ticket&& from) : value(from.value) { from.value = 0; }
};

Ticket build(int base) {
    Ticket result(base);
    result.value += 3;
    return result;
}

int main() {
    // The value is the same with NRVO and with the implicit move.
    Ticket result = build(14);
    return result.value;
}
