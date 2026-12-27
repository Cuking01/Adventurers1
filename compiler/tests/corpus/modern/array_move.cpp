#include <array>
#include <utility>

struct Ticket {
    int key;
    Ticket(int v) : key(v) {}
    Ticket(const Ticket&) = delete;
    Ticket(Ticket&& old) : key(old.key) { old.key = 0; }
};

int main() {
    Ticket slots[] = {Ticket(1), Ticket(2), Ticket(4)};
    auto c = std::to_array(std::move(slots));
    return slots[0].key * 100 + c[2].key * 10 + c[0].key;
}
