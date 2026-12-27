struct X {
    int a = 4;
};
struct Y {
    int b = 7;
    int score() const { return b; }
};
struct Full : X, Y {
    int product() const { return a * b; }
};
using F = int (Full::*)() const;
using G = int (Y::*)() const;
int inspect();
int snapshot = inspect();
F rules[] = {&Y::score, &Full::product};
G rev = static_cast<G>(&Full::product);
int inspect() {
    if (!rules[0] || !rules[1] || !rev) return -1;
    Full state;
    return (state.*rules[0])() + (state.*rules[1])() + (state.*rev)();
}
int main() {
    return snapshot * 100 + inspect();
}
