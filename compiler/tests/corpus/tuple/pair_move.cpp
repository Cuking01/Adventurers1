#include <utility>

struct Ticket {
    int id;
    explicit Ticket(int i) : id(i) {}
    Ticket(const Ticket&) = delete;
    Ticket(Ticket&& other) : id(other.id) { other.id = 0; }
    Ticket& operator=(Ticket&& other) {
        id = other.id;
        other.id = 0;
        return *this;
    }
};

int main() {
    std::pair<Ticket, int> start(Ticket(4), 3);
    std::pair<Ticket, double> wider(std::move(start));
    if (wider.first.id != 4 || wider.second != 3 || start.first.id != 0) return -1;
    auto next = std::make_pair(Ticket(5), 2);
    wider = std::move(next);
    if (next.first.id != 0) return -2;
    std::pair<Ticket, double> copy(Ticket(6), 7.5);
    copy.swap(wider);
    return copy.first.id * 100 + int(copy.second) * 10 + wider.first.id;
}
