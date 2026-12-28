template <class T> struct Tag {};
template <class K> struct Registry {
    template <class V> struct Entry;
};
template <> template <> struct Registry<Tag<int>>::Entry<Tag<bool>> {
    Registry* owner;
    Entry* previous;
    int n;
};
using Table = Registry<Tag<int>>;
int main() {
    Table table;
    Table::Entry<Tag<bool>> one{&table, nullptr, 4};
    Table::Entry<Tag<bool>> two{&table, &one, 7};
    return two.previous->n + two.n + (two.owner == &table);
}
