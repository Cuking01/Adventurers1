template <class... Ts> constexpr int count() {
    return sizeof...(Ts);
}
template <int... I> struct Table {
    static constexpr int size = sizeof...(I);
    static int score() {
        int values[] = {3, (I * 2)..., 11};
        int total = 0;
        for (int v : values)
            total = total * 3 + v;
        return total;
    }
};
template <int... I> int calculate() {
    return Table<I...>::score() + sizeof...(I);
}
template <class... Ts> int apply(Ts... args) {
    return count<Ts...>() + sizeof...(args) * 10 + (0 + ... + int(args));
}
static_assert(count<int, long, double>() == 3);
static_assert(Table<>::size == 0);
int main() {
    return apply(3, 5.5, true) + apply() + calculate<2, 3, 4>() + calculate<>();
}
