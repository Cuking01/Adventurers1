#include <algorithm>

struct Ticket {
    int id;
    Ticket(int value) : id(value) {}
    Ticket(const Ticket&) = delete;
    Ticket(Ticket&& other) : id(other.id) { other.id = -1; }
    Ticket& operator=(Ticket&& other) {
        if (this != &other) {
            id = other.id;
            other.id = -1;
        }
        return *this;
    }
    bool operator<(const Ticket& other) const { return id < other.id; }
};

int main() {
    Ticket slots[] = {Ticket(4), Ticket(2), Ticket(3)};
    std::sort(slots, slots + 3);
    std::reverse(slots, slots + 3);
    std::reverse(slots, slots);
    return slots[0].id * 100 + slots[1].id * 10 + slots[2].id;
}
