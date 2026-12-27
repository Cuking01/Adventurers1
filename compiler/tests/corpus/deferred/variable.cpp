template <class... Ts> struct Box {};
template <class T> struct NeedSize {};
template <class T> inline constexpr unsigned count = NeedSize<T>::value;
template <unsigned I, class T> decltype(auto) access(T&&) {
    if constexpr (I >= count<T>)
        return 1;
    else
        return 4;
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
