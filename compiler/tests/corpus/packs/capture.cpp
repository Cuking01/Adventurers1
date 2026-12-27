template <class... Ts> int count(Ts&... xs) {
    auto save = [xs...] { return (0 + ... + xs); };
    auto change = [&xs...] { ((++xs), ...); };
    change();
    return save();
}
int main() {
    int x = 3, y = 8;
    int before = count(x, y);
    return before * 10 + x + y + count();
}
