template <class T> struct Value {
    T x;
};
template <class T> constexpr Value<T> operator-(Value<T> v) {
    return Value<T>{-v.x};
}
template <class T> constexpr int operator+(int a, Value<T> b) {
    return a + b.x;
}
constexpr int operator+(int a, Value<bool> b) {
    return a + (b.x ? 12 : 0);
}
static_assert(2 + Value<bool>{true} == 14);
int main() {
    Value<int> i{5};
    return 100 + -i + Value<bool>{true};
}
