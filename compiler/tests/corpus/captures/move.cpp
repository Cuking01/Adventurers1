#include <utility>

struct Ticket {
    int id;
    Ticket(int n) : id(n) {}
    Ticket(const Ticket&) = delete;
    Ticket(Ticket&& from) : id(from.id) { from.id = 0; }
};

int main() {
    Ticket token{5};
    auto next = [t = std::move(token)]() mutable { return t.id++; };
    int a = next();
    int b = next();
    return a * 100 + b * 10 + token.id;
}
