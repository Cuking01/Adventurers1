struct Order {
    int id;
    int kind;
    Order(int number) : id(number), kind(0) {}
    Order(const Order& other) : id(other.id), kind(1) {}
    Order(Order&& other) : id(other.id), kind(2) { other.id = 0; }
};

int main() {
    Order pending(6);
    Order copy(pending);
    Order active(static_cast<Order&&>(pending));
    if (pending.id != 0) return -1;
    return copy.kind * 1000 + active.kind * 100 + copy.id * 10 + active.id;
}
