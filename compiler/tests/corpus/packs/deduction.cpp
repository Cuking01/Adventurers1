template <class... T> int score(T... values) {
    return sizeof...(T) * 100 + (0 + ... + int(values));
}
template <class T, class... Rest> int cascade(T front, Rest... rest) {
    if constexpr (sizeof...(Rest) == 0)
        return front;
    else
        return front * 2 + cascade(rest...);
}
template <class... T> int wrap(T... xs) {
    return score(1, xs..., 7);
}
int main() {
    return score<int>(3.5, 7, 2) + wrap() + wrap(1, 2.5) + cascade(3, 7, 2, 1);
}
