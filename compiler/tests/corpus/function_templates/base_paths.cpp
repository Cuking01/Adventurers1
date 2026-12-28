template <class T> struct Meter {
    T amount;
};
struct Marker {
    int id;
};
struct Quest : Marker, Meter<int> {};
struct Current : Quest {};

template <class T> constexpr T read(const Meter<T>& value) {
    return value.amount;
}
template <class T> void add(Meter<T>& value, T change) {
    value.amount += change;
}
template <class T> void doubleAmount(Meter<T>* value) {
    value->amount *= 2;
}
template <class T> int take(Meter<T> value) {
    return ++value.amount;
}
template <class T> int takeTemporary(Meter<T>&& value) {
    return value.amount;
}

constexpr Current example{{{4}, {7}}};
static_assert(read(example) == 7);

int main() {
    Current quest = example;
    add(quest, 3);
    doubleAmount(&quest);
    int copy = take(quest);
    int temp = takeTemporary(Current{{{6}, {8}}});
    return quest.id * 10000 + quest.amount * 100 + copy + temp;
}
