int calls = 0;
int next() { return ++calls; }
struct Slot {
    int id;
    Slot(int n) : id(n) {}
};
auto makeSlot() { return Slot(next()); }
auto first = makeSlot();
auto second = makeSlot();
auto& alias = first;
auto* other = &second;

int main() {
    alias.id += 7;
    other->id += 2;
    return 100 * calls + first.id * 10 + second.id;
}
