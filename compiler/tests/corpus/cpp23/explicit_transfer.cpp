int copies, destroyed;
struct Item {
    int n;
    Item(int x) : n(x) {}
    Item(const Item& other) : n(other.n) { ++copies; }
    ~Item() { ++destroyed; }
    int take(this Item self, int k) { return self.n += k; }
    int read(this const Item& self);
    int& slot(this Item& self) { return self.n; }
    int slot(this Item&& self) { return self.n + 1; }
};

int Item::read(this const Item& self) { return self.n; }

int main() {
    Item a{10};
    int value = a.take(2);
    if (copies != 1 || destroyed != 1 || a.read() != 10) return 1;
    a.slot() += 8;
    using Read = int (*)(const Item&);
    Read read = &Item::read;
    value += read(a);
    value += Item{11}.slot();
    return destroyed == 2 && copies == 1 ? value : 2;
}
