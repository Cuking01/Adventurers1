struct Base {
    static constexpr int cost = 3;
    static constexpr int score(int n) { return cost * n; }
};
struct Left : Base {};
struct Right : Base {};
struct Hidden : private Base {};
struct Board : Left, Right {};
struct OpenLeft : Left, Hidden {};
struct OpenRight : Hidden, Right {};

constexpr int choose() {
    Board top{};
    OpenLeft left{};
    OpenRight right{};
    return top.score(2) + top.cost + left.cost * 10 + right.cost * 100;
}
static_assert(choose() == 339);
int main() {
    return choose();
}
