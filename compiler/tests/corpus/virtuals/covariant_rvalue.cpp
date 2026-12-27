struct Header {
    int n = 5;
};
struct Badge {
    int id = 8;
};
struct Tagged : Header, Badge {};
struct Lookup {
    virtual Badge&& take() = 0;
};
struct Current : Lookup {
    Tagged item;
    Tagged&& take() override { return static_cast<Tagged&&>(item); }
};
int main() {
    Current current;
    Lookup& base = current;
    Badge&& badge = base.take();
    ++badge.id;
    return current.item.id * 10 + current.item.n;
}
