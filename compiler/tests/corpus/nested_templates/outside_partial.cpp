struct Marker {
    template <class T, class U> struct Same;
};
template <class T> struct Marker::Same<T, T>;
using Exact = Marker::Same<int, int>;
Exact* address;
template <class Item> struct Marker::Same<Item, Item> {
    Item bonus;
};
template <class T, class U> struct Marker::Same {
    T first;
    U second;
};
int main() {
    Exact exact{2};
    address = &exact;
    Marker::Same<double, int> pair{3.0, 5};
    return address->bonus + int(pair.first) * pair.second;
}
