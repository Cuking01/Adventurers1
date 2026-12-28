template <class T> struct Group;
template <> struct Group<int> {
    template <class Item> struct Value;
};
// Group<int> already has an independent class body. Its members use a
// single template head, just as for ordinary enclosing classes.
template <class V> struct Group<int>::Value {
    V x;
};
template <class V> struct Group<int>::Value<V*> {
    V* x;
};
template <> struct Group<int>::Value<char> {
    int x = 7;
};
int main() {
    Group<int>::Value<int> value{4};
    Group<int>::Value<int*> address{&value.x};
    return *address.x + Group<int>::Value<char>{}.x;
}
