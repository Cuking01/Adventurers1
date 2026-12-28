struct Node {
    int n;
    int* self;
    constexpr Node(int x) : n(x), self(&n) {}
    constexpr Node(const Node& source) : n(source.n + 1), self(&n) {}
};
struct Group {
    Node a, b;
};
constexpr int run() {
    Group one{Node{4}, Node{7}};
    Group two = one;
    ++*two.b.self;
    return one.b.n * 10 + two.b.n;
}
static_assert(run() == 79);
int main() {
    return run();
}
