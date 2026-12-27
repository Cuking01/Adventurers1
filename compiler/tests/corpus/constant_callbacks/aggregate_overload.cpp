constexpr int boost(int n) {
    return n + 2;
}
constexpr double boost(double n) {
    return n * 2;
}
using Callback = int (*)(int);
struct Table {
    Callback op;
};
constexpr Table table{boost};
static_assert(table.op(3) == 5);
int main() {
    Table other{&boost};
    return other.op(table.op(1));
}
