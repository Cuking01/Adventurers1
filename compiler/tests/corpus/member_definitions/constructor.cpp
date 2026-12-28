struct Strength {
    int value;
    template <class T> explicit Strength(T v);
};
template <class U> Strength::Strength(U n) : value(int(n) + 1) {}
int main() {
    return Strength{4}.value;
}
