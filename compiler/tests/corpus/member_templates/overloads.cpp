struct Rule {
    int rate(int) const { return 5; }
    template<class T> int rate(T) const { return 9; }
    template<class T> int operator()(T x) const { return int(x) + rate(x); }
};
int main() {
    const Rule f;
    return f(1) * 100 + f(0.5) * 10 + f.rate<int>(0);
}
