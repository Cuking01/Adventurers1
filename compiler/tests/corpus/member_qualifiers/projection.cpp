struct Leaf {
    constexpr int value() & { return 1; }
    constexpr int value() const& { return 2; }
    constexpr int value() && { return 3; }
    constexpr int value() const&& { return 4; }
};
struct Node {
    Leaf slot;
};

constexpr int project() {
    auto member = &Node::slot;
    Node n{};
    const Node c{};
    auto p = &c;
    return (n.*member).value() + (p->*member).value() * 10 + (Node{}.*member).value() * 100 +
           (static_cast<const Node&&>(c).*member).value() * 1000;
}

static_assert(project() == 4321);
int main() {
    return project();
}
