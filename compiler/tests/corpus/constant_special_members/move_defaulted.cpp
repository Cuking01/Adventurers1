#include <utility>
struct Node {
    int value;
    constexpr Node(int x) : value(x) {}
    constexpr Node(const Node& other) : value(other.value + 2) {}
    constexpr Node& operator=(const Node& other) {
        value = other.value + 5;
        return *this;
    }

  private:
    Node(Node&&) = default;
    Node& operator=(Node&&) = default;
};
struct Box {
    Node node;
    constexpr Box(int n) : node(n) {}
    Box(const Box&) = default;
    Box(Box&&) = default;
    Box& operator=(const Box&) = default;
    Box& operator=(Box&&) = default;
};
constexpr int score() {
    Box a{6};
    Box b(std::move(a));
    Box c{0};
    c = std::move(b);
    return b.node.value * 100 + c.node.value;
}
static_assert(score() == 813);
int main() {
    return score();
}
