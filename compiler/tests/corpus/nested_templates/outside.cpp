struct Inventory {
    template <class T> struct Slot;
};

using Ready = Inventory::Slot<int>;
Ready* selected = nullptr;

template <class Item> struct Inventory::Slot {
    Item count;
    Slot* previous;
    int available() const { return int(count) + (previous ? int(previous->count) : 0); }
};

int main() {
    Ready lower{3, nullptr};
    Inventory::Slot<int> upper{6, &lower};
    selected = &upper;
    Inventory::Slot<double> other{2.5, nullptr};
    return 10 * selected->available() + other.available();
}
