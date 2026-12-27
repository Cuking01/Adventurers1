struct Tag {};
struct Marker {};
struct Parent {
    int x;
    int y;
};
struct Derived : Tag, Parent, Marker {};
struct Chained : Derived {};
struct Local : Tag {
    int score;
};
int main() {
    Chained v{};
    v.x = 7;
    v.y = 11;
    auto& [x, y] = v;
    auto [snapshot, old] = v;
    x += y;
    y += 4;
    Local w{};
    auto& [n] = w;
    n = 3;
    return snapshot + old + v.x + v.y + w.score;
}
