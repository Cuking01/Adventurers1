namespace game {
template <class T> struct Queue {
    T items[3];
    int reads;
    // A single member must not be mixed with a free end().
    constexpr T* begin() { return items + 1; }
};
template <class T> constexpr T* begin(Queue<T>& q) {
    q.reads = q.reads * 10 + 1;
    return q.items;
}
template <class T> constexpr T* end(Queue<T>& q) {
    q.reads = q.reads * 10 + 2;
    return q.items + 3;
}
} // namespace game
constexpr int* begin(game::Queue<int>& q) {
    return q.items + 2;
}
constexpr int* end(game::Queue<int>& q) {
    return q.items + 2;
}
constexpr int test(int n) {
    game::Queue<int> q{{1, 2, 3}, 0};
    for (auto& x : q)
        x += n;
    return q.reads * 1000 + q.items[0] * 100 + q.items[1] * 10 + q.items[2];
}
static_assert(test(2) == 12345);
int main() {
    return test(4);
}
