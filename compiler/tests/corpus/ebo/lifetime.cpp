int events;
struct Hook {
    Hook() { events = events * 10 + 1; }
    Hook(const Hook&) { events = events * 10 + 2; }
    Hook& operator=(const Hook&) { events = events * 10 + 3; return *this; }
    ~Hook() { events = events * 10 + 4; }
    int read() const { return 7; }
};
struct Value : Hook {
    int n;
    Value(int x) : n(x) {}
    int score() const { return n + read(); }
};
static_assert(sizeof(Value) == sizeof(int));
int main() {
    {
        Value a(10);
        Value b(a);
        a.n = 30;
        static_cast<Hook&>(a) = b;
        if (a.n != 30 || b.n != 10) return -1;
        b = a;
        if (b.score() != 37) return -2;
    }
    return events;
}
