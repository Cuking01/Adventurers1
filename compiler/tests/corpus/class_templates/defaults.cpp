template <class T = int, int Step = 3>
struct Counter {
    T value;
    void advance() { value += Step; }
};

int main() {
    Counter<> normal{2};
    Counter<int, 3>& alias = normal;
    Counter<double> fractional{1.5};
    Counter<int, 4> fast{2};
    alias.advance();
    fractional.advance();
    fast.advance();
    return normal.value * 100 + int(fractional.value * 2) * 10 + fast.value;
}
