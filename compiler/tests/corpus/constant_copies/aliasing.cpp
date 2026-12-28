struct Ticket {
    int id;
    constexpr Ticket(int n) : id(n) {}
    template <class T> constexpr Ticket(T& source) : id(++source.id) {}
};

constexpr int peek(Ticket t) {
    return t.id;
}

constexpr int run() {
    Ticket first{5};
    int id = peek(first);
    return id * 10 + first.id;
}

static_assert(run() == 66);
int main() {
    return run();
}
