template <class T> int address(const T&&) = delete;
template <class T> int address(const T& value) {
    return int(value);
}
template <class T> int score(T) = delete;
int score(double value) {
    return int(value * 2);
}
struct Checker {
    template <class T> int check(T&&) const = delete;
    int check(int n) const { return n + 1; }
};
int main() {
    int x = 13;
    return address(x) + score(3.5) + Checker{}.check(4);
}
