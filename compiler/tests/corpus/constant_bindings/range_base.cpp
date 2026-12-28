namespace game {
struct Row {
    int data[3];
    constexpr int* begin() { return data; }
    constexpr int* end() { return data + 3; }
};
struct Header {
    int n;
};
struct Group : Header, Row {};
constexpr int* begin(Group& v) {
    return v.data + 2;
}
constexpr int* end(Group& v) {
    return v.data + 3;
}
} // namespace game
constexpr int sum(int n) {
    game::Group g{{17}, {{1, n, 4}}};
    int total = 0;
    for (int value : g)
        total += value;
    return total;
}
static_assert(sum(5) == 10);
int main() {
    return sum(17);
}
