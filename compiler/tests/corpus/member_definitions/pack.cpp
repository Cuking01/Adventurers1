struct Policy {
    template <class... Ts> int score(Ts...);
};
template <class... Us> int Policy::score(Us... values) {
    return (0 + ... + values);
}
int main() {
    return Policy{}.score(2, 3, 4);
}
