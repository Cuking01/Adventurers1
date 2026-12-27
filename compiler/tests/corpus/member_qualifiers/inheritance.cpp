struct Left {
    int pad;
};
struct Base {
    int n;
    constexpr int read() & { return n + 1; }
    constexpr int read() && { return n + 2; }
    constexpr int read() const& { return n + 3; }
    constexpr int read() const&& { return n + 4; }
};
struct Derived : Left, Base {
    using Base::read;
    constexpr int read() & { return n + 5; }
};

constexpr int use() {
    Derived d{{1}, {20}};
    const Derived c{{2}, {30}};
    return d.read() + d.Base::read() + static_cast<Derived&&>(d).read() + c.read() +
           static_cast<const Derived&&>(c).read();
}

static_assert(use() == 135);
int main() {
    return use();
}
