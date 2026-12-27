template <class T> struct Cell {
    T value;
};

template <template <class> class Storage, class T> struct Slot {
    Storage<T> item;
};
template <template <class> class Storage, class T> Slot(Storage<T>) -> Slot<Storage, T>;

template <template <class> class Storage, class T> struct Cost {
    T amount;
    explicit Cost(Storage<T> input) : amount(input.value) {}
};
int main() {
    Slot slot{Cell<int>{7}};
    Cost price(Cell<int>{2});
    return slot.item.value - price.amount;
}
