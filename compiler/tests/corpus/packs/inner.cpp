template <class... Ts> int sum(Ts... xs) {
    return (0 + ... + xs);
}
template <class... Ts> struct Tag {
    static constexpr int size = sizeof...(Ts);
};
template <class... Ts> int nested(Ts... args) {
    int a = sum((args + sum(args...))...);
    int b = (Tag<Ts...>::size + ... + args);
    int c = sum(((0 + ... + args) - args)...);
    return a * 100 + b * 10 + c;
}
int main() {
    return nested(1, 2, 3) + nested();
}
