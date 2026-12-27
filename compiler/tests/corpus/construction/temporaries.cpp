int trace;
int live;
struct Box {
    int n;
    Box(int x = 1, int y = 0) : n(x + y) { ++live; }
    ~Box() {
        trace = trace * 10 + n;
        --live;
    }
    void consume() && { n += live; }
};
int main() {
    int x = 1;
    if (true) Box(1, 2).consume();
    Box(x).consume();
    Box(2);
    Box(x, x);
    Box();
    Box(x + 1).consume();
    {
        Box(named);
        named.n += live;
    }
    return trace + live;
}
