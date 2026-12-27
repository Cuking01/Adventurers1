struct Value {
    int n = 4;
};
struct Left : private Value {
    int value() const { return n; }
};
struct Right : protected Value {};
struct Pair : Left, Right {
    int sum() {
        Right::n = 8;
        return Left::value() + Right::n;
    }
};
int main() {
    Pair p;
    return p.sum();
}
