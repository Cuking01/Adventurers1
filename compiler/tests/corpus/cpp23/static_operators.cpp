struct Twice {
    static constexpr int operator()(int n) { return n * 2; }
    static int operator[](int n) { return n + 3; }
};
static_assert(Twice{}(4) == 8);
int main() {
    Twice t;
    return t(3) + t[4];
}
