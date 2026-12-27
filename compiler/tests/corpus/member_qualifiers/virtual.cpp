struct First {
    int n = 10;
};
struct Base {
    int value = 7;
    virtual int use() & { return value + 1; }
    virtual int use() && { return value + 2; }
    virtual int use() const& { return value + 3; }
    virtual int use() const&& { return value + 4; }
};
struct Derived : First, Base {
    int use() && override { return value + n + 20; }
    int use() & override { return value + n + 10; }
    int use() const&& override { return value + n + 40; }
    int use() const& override { return value + n + 30; }
};

int dispatch(Base& b, const Base& c) {
    int x = b.use() + 100 * static_cast<Base&&>(b).use();
    int y = c.use() + 100 * static_cast<const Base&&>(c).use();
    return x + y * 10000;
}

int main() {
    Derived d;
    return dispatch(d, d) + d.Base::use() + Derived{}.Base::use();
}
