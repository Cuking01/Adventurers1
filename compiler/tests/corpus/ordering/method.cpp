struct Rank {
    template <class T> int value(T) const { return 1; }
    template <class T> int value(T*) const { return 2; }
    template <class T> int value(const T*) const { return 3; }
};
int main() {
    int x = 2;
    const int y = 4;
    const Rank r{};
    return r.value(x) * 100 + r.value(&x) * 10 + r.value(&y);
}
