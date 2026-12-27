struct Slot {
    int key = 11;
};
struct Value {
    int amount = 7;
};
struct Entry : Slot, Value {};

int choose(Entry* entry, Value* base, bool takeEntry) {
    const Entry* view = entry;
    auto a = takeEntry ? view : base;
    auto b = takeEntry ? base : view;
    auto c = takeEntry ? 0 : base;
    return (a ? a->amount : 1) + (b ? b->amount : 3) + (c != nullptr) + 10 * (entry == base) +
           20 * (base == entry) + 40 * (entry != base) +
           80 * (entry == base && entry <= base && base >= entry);
}

int main() {
    Entry e;
    const void* address = &e;
    return choose(&e, &e, true) + choose(&e, &e, false) + choose(nullptr, nullptr, true) +
           choose(&e, nullptr, false) + (address == &e) + ((true ? &e : address) == address);
}
