int plus(int n) {
    return n + 1;
}
int twice(int n) {
    return n * 2;
}
using Fn = int(int);
Fn& choose(bool a) {
    return a ? plus : twice;
}
int main() {
    Fn& f = choose(false);
    auto& g = choose(true);
    auto h = choose(false);
    int (&recur)(int) = g;
    return f(2) + recur(3) + (h == &f ? 10 : 0) + (*h)(4);
}
