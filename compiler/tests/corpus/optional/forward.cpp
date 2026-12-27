#include <optional>
#include <utility>

int moves;

struct Ticket {
    int id;
    explicit Ticket(int n) : id(n) {}
    Ticket(const Ticket&) = delete;
    Ticket(Ticket&& source) : id(source.id) {
        source.id = 0;
        ++moves;
    }
};

struct Order {
    Ticket ticket;
    int code;
    Order(int& count, const int& start, Ticket&& t, int&& scale, int extra)
        : ticket(std::move(t)), code(start * scale + extra) {
        ++count;
    }
};

int main() {
    int count = 0;
    const int base = 5;
    Ticket key(7);
    auto current = std::make_optional<Order>(count, base, std::move(key), 3, 2);
    if (count != 1 || moves != 1 || key.id != 0) return -1;
    if (current->ticket.id != 7 || current->code != 17) return -2;
    Ticket next(9);
    current.emplace(count, base, std::move(next), 4, 1);
    if (count != 2 || moves != 2 || next.id != 0) return -3;
    return current->ticket.id * 100 + current->code;
}
