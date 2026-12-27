int order = 0;

struct Ticket {
    int id = 0;
    Ticket() = default;
    Ticket(const Ticket&) = delete;
    Ticket(Ticket&& other) : id(other.id) {
        order = order * 10 + id;
        other.id = 0;
    }
};

struct Slot {
    Ticket ticket;
};

struct Queue {
    Slot slots[2];
};

int main() {
    Queue pending;
    pending.slots[0].ticket.id = 3;
    pending.slots[1].ticket.id = 7;
    Queue ready(static_cast<Queue&&>(pending));
    if (pending.slots[0].ticket.id != 0 || pending.slots[1].ticket.id != 0) return -1;
    return order * 100 + ready.slots[0].ticket.id * 10 + ready.slots[1].ticket.id;
}
