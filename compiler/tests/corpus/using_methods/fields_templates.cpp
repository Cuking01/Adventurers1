struct Low {
    int bias = 2;
};
struct High {
    int bias = 4;
};
template <class A, class B> struct Pick : A, B {
    using B::bias;
    constexpr int read() const { return bias; }
};
template <class T> struct Outer : Pick<Low, T> {
    using Pick<Low, T>::bias;
    int twice = bias * 2;
};
static_assert(Pick<High, Low>{}.read() == 2);
int main() {
    Outer<High> p;
    int& selected = p.bias;
    ++selected;
    return 100 * p.read() + p.twice + p.Low::bias;
}
