template <class... Types> struct List {};
template <class... T> struct Size {
    static constexpr int value = 0;
};
template <class Head, class... Tail> struct Size<Head, Tail...> {
    static constexpr int value = 1 + Size<Tail...>::value;
};
template <class T> struct Report {
    static constexpr int value = 0;
};
template <class... Ts> struct Report<List<Ts...>> {
    static constexpr int value = 10 + sizeof...(Ts);
};
template <class... Ts> constexpr int count(List<Ts...>) {
    return sizeof...(Ts);
}
static_assert(Size<int, bool, double>::value == 3);
static_assert(Report<List<>>::value == 10);
int main() {
    List<bool, int> a;
    return count(a) * 10 + count(List<>{}) + Report<List<int, bool, double>>::value;
}
