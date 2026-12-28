namespace game {
int live = 0;
int calls = 0;
struct Cursor {
    int* p;
    Cursor(int* q) : p(q) { ++live; }
    Cursor(const Cursor&) = delete;
    ~Cursor() {
        --live;
        calls = calls * 10 + 4;
    }
    int& operator*() const { return *p; }
    void operator++() { ++p; }
};
struct End {
    int* p;
    End(int* q) : p(q) { ++live; }
    End(const End&) = delete;
    ~End() {
        --live;
        calls = calls * 10 + 3;
    }
};
bool operator!=(const Cursor& it, const End& end) {
    return it.p != end.p;
}
struct Range {
    int data[3];
};
Cursor begin(Range& r) {
    calls = calls * 10 + 1;
    return Cursor(r.data);
}
End end(Range& r) {
    calls = calls * 10 + 2;
    return End(r.data + 3);
}
} // namespace game
int scan(bool early) {
    game::Range r{{2, 3, 4}};
    for (int& x : r) {
        if (game::live != 2) return -1;
        if (x == 2) continue;
        if (early) return x;
        x += 4;
        break;
    }
    return r.data[1];
}
int main() {
    int a = scan(false);
    if (game::live != 0 || game::calls != 1234) return -2;
    game::calls = 0;
    int b = scan(true);
    if (game::live != 0 || game::calls != 1234) return -3;
    return a * 10 + b;
}
