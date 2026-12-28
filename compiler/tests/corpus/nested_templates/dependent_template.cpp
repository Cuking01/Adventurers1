template <class T> struct Self {
    T value;
};
template <template <class> class Storage> struct Table {
    template <class T> struct Entry;
};
template <template <class> class Container> template <class Item> struct Table<Container>::Entry {
    Container<Item> current;
    Item read() const { return current.value; }
};
int main() {
    Table<Self>::Entry<int> item{{6}};
    return item.read();
}
