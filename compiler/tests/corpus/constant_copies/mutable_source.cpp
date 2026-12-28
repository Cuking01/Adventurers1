#include <type_traits>

struct Leaf {
    int n;
    constexpr Leaf(int x) : n(x) {}
    Leaf(Leaf&) = default;
    template <class T> constexpr Leaf(T& source) : n(source.n + 10) {}
};

struct Node {
    Leaf leaves[2];
};
static_assert(std::is_constructible_v<Node, Node&>);
static_assert(!std::is_copy_constructible_v<Node>);

constexpr int read() {
    Node node{{Leaf{3}, Leaf{4}}};
    Node copy = node;
    return copy.leaves[0].n + copy.leaves[1].n;
}
static_assert(read() == 7);
int main() {
    return read();
}
