struct Score {
    int n;
    template <class T> constexpr Score& operator=(T& other) && {
        n = other.n + 2;
        return *this;
    }
};

constexpr int read() {
    Score a{6}, b{3};
    b = a;
    int saved = b.n;
    static_cast<Score&&>(b) = a;
    return saved * 10 + b.n;
}
static_assert(read() == 68);
int main() {
    return read();
}
