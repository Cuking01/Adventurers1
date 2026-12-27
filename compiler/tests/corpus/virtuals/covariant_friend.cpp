struct Policy;
struct Header {
    int id = 5;
};
struct Cost {
    int price = 7;
};
class Secret : Header, Cost {
    friend struct Policy;
};
struct Quote {
    virtual const Cost* lookup() = 0;
};
struct Policy : Quote {
    Secret item;
    Secret* lookup() override { return &item; }
};
int main() {
    Policy chosen;
    Quote* q = &chosen;
    return q->lookup()->price;
}
