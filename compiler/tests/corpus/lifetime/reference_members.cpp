int live = 0, order = 0;
struct Token {
    int n;
    Token(int x) : n(x) {
        ++live;
        order = order * 10 + x;
    }
    Token(const Token&) = delete;
    ~Token() {
        --live;
        order = order * 10 + n;
    }
};
struct View {
    const Token& first;
    const Token& second;
};
struct Slot {
    const int& n;
};
struct Indirect {
    const Slot& slot;
};
struct Rvalue {
    Token&& value;
};
int main() {
    {
        View v{Token{1}, Token{2}};
        if (live != 2 || order != 12) return -1;
        View other = v;
        if (&v.first != &other.first || other.second.n != 2) return -2;
    }
    if (live != 0 || order != 1221) return -3;
    order = 0;
    {
        const auto& ref = Indirect{Slot{Token{3}.n}};
        Rvalue moved{Token{4}};
        if (live != 2 || order != 34) return -4;
        if (ref.slot.n != 3 || moved.value.n != 4) return -5;
    }
    if (live != 0 || order != 3443) return -6;
    order = 0;
    {
        Slot list[]{{Token{5}.n}, {Token{6}.n}};
        if (live != 2 || order != 56) return -7;
        if (list[0].n + list[1].n != 11) return -8;
    }
    return live * 10000 + order;
}
