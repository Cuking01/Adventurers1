template <class... Ts> struct Box {};
template <class T> struct NeedSize {};
template <class T> using wanted = typename NeedSize<T>::type;
template <unsigned I, class T> decltype(auto) access(T&&) {
    if constexpr (true)
        return 1;
    else {
        using A = wanted<T>;
        return 4;
    }
}
template <unsigned I, class... Ts> decltype(auto) access(Box<Ts...>&) {
    return 2;
}
template <unsigned I, class... Ts> decltype(auto) access(const Box<Ts...>&) {
    return 3;
}
int main() {
    Box<int, double> v;
    const auto& cv = v;
    return 10 * access<0>(v) + access<0>(cv);
}
