template <class T> struct Info {};
template <> struct Info<int> {
    static constexpr int key = 7;
};
template <class T> constexpr int key_v = Info<T>::key;
template <class T> constexpr int weight(T item) {
    return item + key_v<T>;
}
template <class T> constexpr int weight(T* item) {
    return weight(*item) * 2;
}
constexpr int total() {
    int first = 5;
    return weight(&first) + weight(first);
}
static_assert(total() == 36);
int main() {
    int second = 7;
    return weight(&second) + total();
}
