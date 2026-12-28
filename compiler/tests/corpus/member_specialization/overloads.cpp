template <class T> struct Score {
    int n;
    int read(T delta) & { return n + int(delta); }
    int read(T delta) const& { return n - int(delta); }
};
template <> int Score<int>::read(int delta) const& {
    return n * delta;
}
int main() {
    Score<int> plain{4};
    const Score<int> other{3};
    return plain.read(2) + other.read(5);
}
