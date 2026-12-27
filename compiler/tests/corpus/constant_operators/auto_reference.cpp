struct Pack {
    int values[2];
    constexpr auto& operator[](int i) { return values[i]; }
    constexpr const auto& operator[](int i) const { return values[i]; }
};
constexpr Pack source{{2, 3}};
constexpr const int& peek() {
    return source[1];
}
constexpr int modify() {
    Pack p = source;
    p[0] += 5;
    return p[0] + peek();
}
static_assert(peek() == 3 && modify() == 10);
int main() {
    return modify();
}
